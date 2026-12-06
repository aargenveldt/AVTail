#pragma once

#include <windows.h>

#include <string>

namespace avtail {

// Laufzeitbilder der Hilfe ([23] "Grafiken und Diagramme"): die Symbole der
// Anwendung, mit dem Originalzeichencode in eine Bitmap gezeichnet
// (IndicatorDrawing, GutterSymbols, GlyphDrawing, Symbol-Ressourcen). Die
// Namen stehen in help::PictureNames() (src/Common/HelpDocument.h).

// Bild als 24-Bit-DIB (BITMAPINFOHEADER + Bildpunkte, von unten nach oben)
// fuer `dpi`. Leer, wenn der Name unbekannt ist.
std::string RenderHelpPictureDib(HINSTANCE instance, const std::wstring& name, int dpi);

// Als RTF-Gruppe "{\pict\dibitmap0 ...}" (Anzeigegroesse fuer 96 DPI = 1:1
// zur Schrift) bzw. als <img> mit data:-URI (BMP) fuer den HTML-Export.
std::string HelpPictureRtf(HINSTANCE instance, const std::wstring& name, int dpi);
std::wstring HelpPictureHtml(HINSTANCE instance, const std::wstring& name, const std::wstring& alt);

}  // namespace avtail
