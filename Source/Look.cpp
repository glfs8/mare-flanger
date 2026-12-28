#include "Look.h"
#include <BinaryData.h>

const Theme themes::all[themes::count] =
{
    { "Mint",      0xffa9cfae, 0xff1f6f78, 0xffd1493f, 0xff1d3f40, 0.90f },
    { "Mustard",   0xffe9b04a, 0xff1f6f78, 0xffc9402a, 0xff233c37, 0.90f },
    { "Peach",     0xfff0b594, 0xff3d5a80, 0xffc23b4a, 0xff2f3540, 0.90f },
    { "Sky",       0xffa9cbe0, 0xff28507a, 0xffe0693a, 0xff203345, 0.90f },
    { "Alabaster", 0xffdedcd0, 0xff2f5a72, 0xffc4513f, 0xff26343f, 0.95f },
};

ClayPack::ClayPack()
{
    const char* p = BinaryData::massinha_bin;
    const auto number = [&p] { const int v = (int) juce::ByteOrder::littleEndianInt (p); p += 4; return v; };
    for (int n = number(); --n >= 0;)
    {
        const juce::String name (juce::CharPointer_ASCII { p });
        p += name.length() + 1;
        Piece q;
        q.w = number(); q.h = number(); q.jpg = number(); q.png = number();
        q.data = p;
        p += q.jpg + q.png;
        pieces[name] = q;
        // "L0_07" e "sea03" sao quadros numerados
        const auto prefix = name.trimCharactersAtEnd ("0123456789");
        if (prefix != name) ++frames[prefix];
        if (name == "plate") scale = (float) q.w / width;
    }
}

juce::String ClayPack::frame (const juce::String& prefix, float v) const
{
    const auto it = frames.find (prefix);
    const int n = it == frames.end() ? 1 : it->second;
    const int i = juce::jlimit (0, n - 1, juce::roundToInt (v * (float) (n - 1)));
    return prefix + (n > 10 ? juce::String (i).paddedLeft ('0', 2) : juce::String (i));
}

// Troca so as massas que mudam de cor, mantendo luz e textura do render (cores base: paleta Mint)
juce::Image ClayPack::load (const juce::String& name, const Theme& t, bool gray) const
{
    const auto it = pieces.find (name);
    jassert (it != pieces.end());
    if (it == pieces.end()) return {};
    const auto& q = it->second;
    const auto rgb = juce::ImageFileFormat::loadFrom (q.data, (size_t) q.jpg);
    const auto alpha = q.png > 0 ? juce::ImageFileFormat::loadFrom (q.data + q.jpg, (size_t) q.png) : juce::Image();
    juce::Image out (juce::Image::ARGB, q.w, q.h, false);

    struct V { float r, g, b; };
    const auto vec = [] (juce::uint32 c) { const juce::Colour k (c); return V { (float) k.getRed(), (float) k.getGreen(), (float) k.getBlue() }; };
    const auto lum = [] (V c) { return 0.3f * c.r + 0.55f * c.g + 0.15f * c.b; };
    const auto unit = [] (float x) { return juce::jlimit (0.0f, 1.0f, x); };
    const auto& base = themes::all[0];
    const V sea = vec (t.sea), red = vec (t.red), panel = vec (t.panel), panel0 = vec (base.panel);
    const float seaLum = lum (vec (base.sea)), redLum = lum (vec (base.red));
    const bool same = &t == &base, plate = name == "plate";

    const juce::Image::BitmapData src (rgb, juce::Image::BitmapData::readOnly);
    std::unique_ptr<juce::Image::BitmapData> mask;
    if (alpha.isValid()) mask = std::make_unique<juce::Image::BitmapData> (alpha, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData dst (out, juce::Image::BitmapData::writeOnly);

    for (int y = 0; y < q.h; ++y)
        for (int x = 0; x < q.w; ++x)
        {
            auto* d = reinterpret_cast<juce::PixelARGB*> (dst.getPixelPointer (x, y));
            const auto a = mask != nullptr ? mask->getPixelColour (x, y).getRed() : (juce::uint8) 255;
            if (a == 0) { d->setARGB (0, 0, 0, 0); continue; }
            const auto c = src.getPixelColour (x, y);
            float r = c.getRed(), g = c.getGreen(), b = c.getBlue();
            if (! same)
            {
                const float top = juce::jmax (r, g, b) + 1;
                const float ws = unit ((juce::jmin (g, b) / (r + 1) - 1.1f) * 5);
                const float wr = unit ((r / (juce::jmax (g, b) + 1) - 1.7f) * 3) * unit (1.6f - std::abs (g - b) / top * 7);
                const float wp = plate ? unit ((g - juce::jmax (r, b)) / top * 14) * (1 - ws) * unit ((top - 60) / 50) : 0.0f;
                if (const float w = ws > 0 ? ws : wr; w > 0)
                {
                    const V to = ws > 0 ? sea : red;
                    const float l = lum ({ r, g, b }) / (ws > 0 ? seaLum : redLum), shine = juce::jmax (0.0f, l - 1) * 40;
                    r += (to.r * l + shine - r) * w; g += (to.g * l + shine - g) * w; b += (to.b * l + shine - b) * w;
                }
                if (wp > 0)
                {
                    r *= 1 + (panel.r / panel0.r - 1) * wp; g *= 1 + (panel.g / panel0.g - 1) * wp; b *= 1 + (panel.b / panel0.b - 1) * wp;
                }
            }
            if (gray)
            {
                const float l = 0.3f * r + 0.5f * g + 0.2f * b;
                r += (l - r) * 0.5f; g += (l - g) * 0.5f; b += (l - b) * 0.5f;
            }
            const auto byte = [] (float v) { return (juce::uint8) juce::jlimit (0.0f, 255.0f, v + 0.5f); };
            d->setARGB (a, byte (r), byte (g), byte (b));
            d->premultiply();
        }
    return out;
}

// Os knobs lisos usam a massa do mar pintada na cor deles
static Theme dressed (const juce::String& piece, Theme t) { if (piece.startsWithChar ('L')) t.sea = t.knob; return t; }

void ClayCache::draw (juce::Graphics& g, const juce::String& name, float x, float y, bool gray)
{
    auto& item = items[gray ? name + "!" : name];
    if (item.image.isNull())
    {
        item.image = pack->load (name, dressed (name, themes::all[theme]), gray);
        bytes += (size_t) (item.image.getWidth() * item.image.getHeight() * 4);
    }
    item.used = ++clock;
    const float s = 1.0f / pack->scale;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.setOpacity (1.0f);
    g.drawImageTransformed (item.image, juce::AffineTransform::scale (s).translated (x, y));

    while (bytes > 90 * 1024 * 1024 && items.size() > 30)
    {   // solta a peca parada ha mais tempo
        auto oldest = items.begin();
        for (auto i = items.begin(); i != items.end(); ++i) if (i->second.used < oldest->second.used) oldest = i;
        bytes -= (size_t) (oldest->second.image.getWidth() * oldest->second.image.getHeight() * 4);
        items.erase (oldest);
    }
}
