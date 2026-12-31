// Captura de lo que suena en una salida de Windows (WASAPI loopback). Sin dependencias de JUCE.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

struct WindowsOutput { std::string id, name; bool isDefault = false; };   // UTF-8

class Loopback
{
public:
    // recibe audio intercalado estereo, cantidad de cuadros, frecuencia de muestreo y si hubo un corte justo antes
    using Sink = std::function<void (const float* stereo, int frames, double rate, bool gap)>;
    explicit Loopback (Sink s) : sink (std::move (s)) {}
    ~Loopback() { stop(); }

    static bool supported();
    static std::vector<WindowsOutput> outputs();
    void start (const std::string& id);   // vacio = la salida predeterminada, y la sigue si cambia
    void stop();
    bool running() const { return ok; }
    double rate() const { return currentRate; }

private:
    void run (std::string id);
    Sink sink; std::thread thread;
    std::atomic<bool> quit { false }, ok { false };
    std::atomic<double> currentRate { 0 };
};
