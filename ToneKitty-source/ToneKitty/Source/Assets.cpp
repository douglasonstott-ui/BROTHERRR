#include "Assets.h"
#include "BinaryData.h"
#include "World.h"
using namespace juce;
JUCE_IMPLEMENT_SINGLETON (Assets)
Assets& Assets::get() { return *getInstance(); }
// The art is split over a few packs so no single file is too big for the compiler or for a GitHub upload
std::unique_ptr<InputStream> Assets::open (const String& n) { for (auto& z : packs) if (const int e = z->getIndexOfFileName (n); e >= 0) return std::unique_ptr<InputStream> (z->createStreamForEntry (e)); return {}; }
Assets::Assets() { const auto add = [this] (const char* d, int n) { packs.push_back (std::make_unique<ZipFile> (new MemoryInputStream (d, (size_t) n, false), true)); }; add (BinaryData::assets1_zip, BinaryData::assets1_zipSize); add (BinaryData::assets2_zip, BinaryData::assets2_zipSize); add (BinaryData::assets3_zip, BinaryData::assets3_zipSize); const auto f = [this] (const char* n) { MemoryBlock b; if (auto s = open (n)) { s->readIntoMemoryBlock (b); } return Typeface::createSystemTypefaceFor (b.getData(), b.getSize()); }; fat = f ("fat.ttf"); narrow = f ("narrow.ttf"); fx = image ("fx.png"); }
Image Assets::image (const String& n) { auto i = cache.find (n); if (i != cache.end()) return i->second; Image im; auto st = open (n); String src = n; if (st == nullptr && n.endsWith (".png")) { src = n.replace (".png", ".jpg"); st = open (src); } if (st != nullptr) im = ImageFileFormat::loadFrom (*st);
    if (auto s = im.isValid() && src.endsWith (".jpg") ? open (src.replace (".jpg", ".a.png")) : nullptr) { auto k = ImageFileFormat::loadFrom (*s).convertedToFormat (Image::RGB); Image o (Image::ARGB, im.getWidth(), im.getHeight(), true); im = im.convertedToFormat (Image::RGB); { const Image::BitmapData c (im, Image::BitmapData::readOnly), q (k, Image::BitmapData::readOnly); Image::BitmapData d (o, Image::BitmapData::writeOnly); for (int y = 0; y < d.height; ++y) for (int x = 0; x < d.width; ++x) d.setPixelColour (x, y, c.getPixelColour (x, y).withAlpha (q.getPixelColour (x, y).getRed())); } im = o; } cache[n] = im; return im; }
Image Assets::toon (int c, int row) { const auto now = Time::getMillisecondCounter(); auto& t = strips[c * 32 + row]; if (t.im.isNull()) if (auto st = open (String (World::coatName (c)) + "_" + String (row) + ".png")) t.im = ImageFileFormat::loadFrom (*st).convertedToFormat (Image::ARGB); t.used = now; auto out = t.im;
    if (now - swept > 2000) { swept = now; for (auto i = strips.begin(); i != strips.end();) if (now - i->second.used > 15000) i = strips.erase (i); else ++i; } return out; }
void Assets::trim (const String& a, const String& b) { for (auto i = cache.begin(); i != cache.end();) { const bool heavy = (i->first.startsWith ("amp_") || i->first.startsWith ("cab_")); if (heavy && i->first != a && i->first != b) i = cache.erase (i); else ++i; } }
void Assets::dropAll() { cache.clear(); strips.clear(); fx = image ("fx.png"); }
