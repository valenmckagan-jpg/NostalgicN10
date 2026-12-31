#include "Loopback.h"

void Loopback::start (const std::string& id) { stop(); quit = false; thread = std::thread ([this, id] { run (id); }); }
void Loopback::stop() { quit = true; if (thread.joinable()) thread.join(); ok = false; }

#if defined (_WIN32)
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>
#include <avrt.h>
#include <mmsystem.h>
#include <cstring>

namespace
{
const CLSID clsidEnumerator = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
const IID iidEnumerator     = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
const IID iidClient         = { 0x1CB9AD4C, 0xDBFA, 0x4C32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } };
const IID iidCapture        = { 0xC8ADBD64, 0xE71E, 0x48A0, { 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17 } };
const IID iidRender         = { 0xF294ACFC, 0x3146, 0x4483, { 0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2 } };
const PROPERTYKEY keyName   = { { 0xA45C254E, 0xDF1C, 0x4EFD, { 0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0 } }, 14 };
const GUID subFloat         = { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };

struct Com { HRESULT hr = CoInitializeEx (nullptr, COINIT_MULTITHREADED); ~Com() { if (SUCCEEDED (hr)) CoUninitialize(); } };
template <typename T> struct Ptr
{
    T* p = nullptr; Ptr() = default; Ptr (const Ptr&) = delete; Ptr& operator= (const Ptr&) = delete; ~Ptr() { reset(); }
    void reset() { if (p != nullptr) { p->Release(); p = nullptr; } }
    T** out() { reset(); return &p; } void** outVoid() { return reinterpret_cast<void**> (out()); }
    T* operator->() const { return p; } explicit operator bool() const { return p != nullptr; }
};
std::string narrow (const wchar_t* w) { if (w == nullptr) return {}; const int n = WideCharToMultiByte (CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr); if (n < 2) return {}; std::string s ((size_t) n, 0); WideCharToMultiByte (CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr); s.resize ((size_t) n - 1); return s; }
std::wstring widen (const std::string& s) { const int n = MultiByteToWideChar (CP_UTF8, 0, s.c_str(), -1, nullptr, 0); if (n < 2) return {}; std::wstring w ((size_t) n, 0); MultiByteToWideChar (CP_UTF8, 0, s.c_str(), -1, &w[0], n); w.resize ((size_t) n - 1); return w; }
std::string idOf (IMMDevice* d) { LPWSTR w = nullptr; if (d == nullptr || FAILED (d->GetId (&w))) return {}; auto s = narrow (w); CoTaskMemFree (w); return s; }
bool enumerator (Ptr<IMMDeviceEnumerator>& e) { return SUCCEEDED (CoCreateInstance (clsidEnumerator, nullptr, CLSCTX_ALL, iidEnumerator, e.outVoid())); }
std::string defaultId (IMMDeviceEnumerator* e) { Ptr<IMMDevice> d; return SUCCEEDED (e->GetDefaultAudioEndpoint (eRender, eConsole, d.out())) ? idOf (d.p) : std::string(); }

// Silencio continuo hacia la salida capturada: asi Windows no detiene la captura cuando el navegador hace una pausa
struct KeepAlive
{
    Ptr<IAudioClient> client; Ptr<IAudioRenderClient> render; UINT32 size = 0;
    void open (IMMDevice* d, const WAVEFORMATEX* f)
    {
        if (FAILED (d->Activate (iidClient, CLSCTX_ALL, nullptr, client.outVoid())) || FAILED (client->Initialize (AUDCLNT_SHAREMODE_SHARED, 0, 2000000, 0, f, nullptr))
            || FAILED (client->GetBufferSize (&size)) || FAILED (client->GetService (iidRender, render.outVoid()))) { render.reset(); return; }
        fill(); client->Start();
    }
    void fill()
    {
        UINT32 used = 0; BYTE* b = nullptr; if (! render || FAILED (client->GetCurrentPadding (&used)) || used >= size) return;
        if (SUCCEEDED (render->GetBuffer (size - used, &b))) render->ReleaseBuffer (size - used, AUDCLNT_BUFFERFLAGS_SILENT);
    }
    ~KeepAlive() { if (render) client->Stop(); }
};
struct Handle { HANDLE h = nullptr; ~Handle() { if (h != nullptr) CloseHandle (h); } };

enum class Kind { none, f32, i16, i24, i32 };
Kind kindOf (const WAVEFORMATEX* f)
{
    WORD tag = f->wFormatTag;
    if (tag == WAVE_FORMAT_EXTENSIBLE && f->cbSize >= 22)
        tag = std::memcmp (&reinterpret_cast<const WAVEFORMATEXTENSIBLE*> (f)->SubFormat, &subFloat, sizeof (GUID)) == 0 ? (WORD) 3 : (WORD) WAVE_FORMAT_PCM;
    if (tag == 3) return f->wBitsPerSample == 32 ? Kind::f32 : Kind::none;
    if (tag != WAVE_FORMAT_PCM) return Kind::none;
    return f->wBitsPerSample == 16 ? Kind::i16 : f->wBitsPerSample == 24 ? Kind::i24 : f->wBitsPerSample == 32 ? Kind::i32 : Kind::none;
}
float sampleAt (const BYTE* p, Kind k)
{
    if (k == Kind::f32) { float v; std::memcpy (&v, p, 4); return v; }
    if (k == Kind::i16) { short v; std::memcpy (&v, p, 2); return (float) v / 32768.0f; }
    if (k == Kind::i24) { const int v = (int) (((unsigned) p[0] << 8) | ((unsigned) p[1] << 16) | ((unsigned) p[2] << 24)); return (float) v / 2147483648.0f; }
    int v; std::memcpy (&v, p, 4); return (float) v / 2147483648.0f;
}
}

bool Loopback::supported() { return true; }

std::vector<WindowsOutput> Loopback::outputs()
{
    std::vector<WindowsOutput> list; Com com; Ptr<IMMDeviceEnumerator> e; if (! enumerator (e)) return list;
    const auto def = defaultId (e.p); Ptr<IMMDeviceCollection> c; UINT n = 0;
    if (FAILED (e->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE, c.out())) || FAILED (c->GetCount (&n))) return list;
    for (UINT i = 0; i < n; ++i)
    {
        Ptr<IMMDevice> d; if (FAILED (c->Item (i, d.out()))) continue;
        WindowsOutput o; o.id = idOf (d.p); o.isDefault = o.id == def; Ptr<IPropertyStore> s;
        if (SUCCEEDED (d->OpenPropertyStore (STGM_READ, s.out()))) { PROPVARIANT v; PropVariantInit (&v); if (SUCCEEDED (s->GetValue (keyName, &v)) && v.vt == VT_LPWSTR) o.name = narrow (v.pwszVal); PropVariantClear (&v); }
        if (o.name.empty()) o.name = "Salida " + std::to_string (i + 1);
        list.push_back (o);
    }
    return list;
}

void Loopback::run (std::string wanted)
{
    Com com; std::vector<float> stereo; timeBeginPeriod (1);
    // prioridad de audio profesional: el sistema no posterga la captura aunque la computadora este ocupada
    DWORD task = 0; const HANDLE pro = AvSetMmThreadCharacteristicsW (L"Pro Audio", &task); if (pro == nullptr) SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    while (! quit)
    {
        ok = false;
        [&]
        {
            Ptr<IMMDeviceEnumerator> e; if (! enumerator (e)) return;
            Ptr<IMMDevice> d; const HRESULT got = wanted.empty() ? e->GetDefaultAudioEndpoint (eRender, eConsole, d.out()) : e->GetDevice (widen (wanted).c_str(), d.out());
            if (FAILED (got) || ! d) return;
            const auto opened = idOf (d.p); Ptr<IAudioClient> client; if (FAILED (d->Activate (iidClient, CLSCTX_ALL, nullptr, client.outVoid()))) return;
            WAVEFORMATEX* f = nullptr; if (FAILED (client->GetMixFormat (&f)) || f == nullptr) return;
            const Kind k = kindOf (f); const int ch = f->nChannels, frame = f->nBlockAlign, step = f->wBitsPerSample / 8; const double sr = f->nSamplesPerSec;
            KeepAlive alive; alive.open (d.p, f); Handle event; event.h = CreateEventW (nullptr, FALSE, FALSE, nullptr);
            HRESULT in = client->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 2000000, 0, f, nullptr);
            if (SUCCEEDED (in)) in = client->SetEventHandle (event.h);
            if (FAILED (in) && SUCCEEDED (d->Activate (iidClient, CLSCTX_ALL, nullptr, client.outVoid()))) in = client->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000, 0, f, nullptr);
            CoTaskMemFree (f); if (FAILED (in) || k == Kind::none || ch < 1) return;
            Ptr<IAudioCaptureClient> cap; if (FAILED (client->GetService (iidCapture, cap.outVoid())) || FAILED (client->Start())) return;
            currentRate = sr; ok = true; DWORD checked = GetTickCount(); bool gap = true;
            while (! quit)
            {
                UINT32 size = 0; HRESULT hr = cap->GetNextPacketSize (&size); if (FAILED (hr)) break;
                while (size > 0)
                {
                    BYTE* data = nullptr; UINT32 n = 0; DWORD flags = 0; hr = cap->GetBuffer (&data, &n, &flags, nullptr, nullptr); if (FAILED (hr)) break;
                    stereo.assign ((size_t) n * 2, 0.0f);
                    if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) == 0 && data != nullptr)
                        for (UINT32 i = 0; i < n; ++i) { const BYTE* p = data + (size_t) i * (size_t) frame; stereo[2 * i] = sampleAt (p, k); stereo[2 * i + 1] = ch > 1 ? sampleAt (p + step, k) : stereo[2 * i]; }
                    if (n > 0) { sink (stereo.data(), (int) n, sr, gap || (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) != 0); gap = false; }
                    cap->ReleaseBuffer (n); hr = cap->GetNextPacketSize (&size); if (FAILED (hr)) break;
                }
                if (FAILED (hr)) break;     // se desconecto o cambio de formato: se vuelve a abrir
                if (wanted.empty() && GetTickCount() - checked > 1000) { checked = GetTickCount(); if (defaultId (e.p) != opened) break; }
                alive.fill(); WaitForSingleObject (event.h, 5);
            }
            client->Stop();
        }();
        ok = false; for (int i = 0; i < 25 && ! quit; ++i) Sleep (20);
    }
    if (pro != nullptr) AvRevertMmThreadCharacteristics (pro);
    timeEndPeriod (1);
}
#else
bool Loopback::supported() { return false; }
std::vector<WindowsOutput> Loopback::outputs() { return {}; }
void Loopback::run (std::string) {}
#endif
