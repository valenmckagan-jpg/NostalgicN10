# NostalgicN10

El sonido de un monitor de campo cercano clásico, de Nostalgic Plugins. Plugin VST3 y programa para Windows 10 y 11 (64 bits).

## Compilarlo en GitHub

1. Descomprimí el zip y entrá a la carpeta `NostalgicN10`.
2. Creá un repositorio público vacío llamado `NostalgicN10`: https://github.com/new
3. Tocá **uploading an existing file**, seleccioná **todo lo que hay dentro** de la carpeta (Ctrl+A), incluida `.github`, y arrastralo.
4. Tocá **Commit changes**.
5. En la pestaña **Actions**, esperá a que "Compilar NostalgicN10" quede en verde.
6. Entrá a esa compilación y, abajo, en **Artifacts**, descargá **INSTALADOR-NostalgicN10**.

Si en Actions no aparece nada, faltó la carpeta `.github`: **Add file > Create new file**, escribí `.github/workflows/compilar.yml` como nombre y pegá el contenido de ese archivo.

La guía de uso está en `LEEME.txt`.

## Licencias

Usa JUCE 8 (AGPLv3 o licencia JUCE). Las tipografías Geist y Michroma usan la SIL Open Font License, incluida en `Assets`.
