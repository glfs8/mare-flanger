#include "Presets.h"

juce::File Presets::testFolder;

namespace
{
const char* const kIds[] = { "rate", "range", "color", "tone", "mix", "output", "matrix", "sync", "division", "voltage", "width" };
constexpr int kCount = 11;
const juce::Identifier kName ("preset"), kFactory ("presetFactory");

struct Factory { const char* name; float v[kCount]; };
//                         rate   range  color  tone    mix    out   matrix sync div volt width
const Factory kFactoryBank[] =
{
    { "Default",         { 0.25f, 0.70f, 0.50f, 18000, 0.50f,  0.0f, 0, 0, 2, 0, 1 } },
    { "Mono Pedal",      { 0.25f, 0.70f, 0.55f, 18000, 0.50f,  1.2f, 0, 0, 2, 1, 0 } },
    { "Slow Jet",        { 0.08f, 0.90f, 0.80f, 18000, 0.50f, -0.5f, 0, 0, 2, 1, 1 } },
    { "Eight Bar Rise",  { 0.25f, 0.95f, 0.65f, 18000, 0.50f,  0.5f, 0, 1, 0, 1, 1 } },
    { "Glass Chorus",    { 0.60f, 0.12f, 0.10f, 18000, 0.50f,  3.4f, 0, 0, 2, 0, 1 } },
    { "Soft Vocal",      { 0.35f, 0.20f, 0.05f,  9000, 0.30f,  2.3f, 0, 0, 2, 0, 1 } },
    { "Ping Tide",       { 0.25f, 0.65f, 0.70f, 18000, 0.50f,  1.2f, 0, 1, 3, 0, 2 } },
    { "Frozen Metal",    { 0.25f, 0.30f, 0.92f, 18000, 0.50f, -1.6f, 1, 0, 2, 0, 1 } },
    { "Fast Wobble",     { 5.50f, 0.08f, 0.20f, 18000, 0.45f,  3.0f, 0, 0, 2, 0, 1 } },
    { "Underwater",      { 0.20f, 0.85f, 0.60f,  3000, 0.75f,  1.5f, 0, 0, 2, 0, 1 } },
};
}

Presets::Presets (juce::AudioProcessorValueTreeState& s) : state (s) { refresh(); }

juce::File Presets::folder()
{
    if (testFolder != juce::File()) return testFolder;
   #if JUCE_MAC
    return juce::File ("~/Library/Audio/Presets/George Faria/Mare");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("George Faria/Mare/Presets");
   #endif
}

void Presets::refresh()
{
    list.clear();
    for (const auto& f : kFactoryBank)
    {
        Item i;
        i.name = f.name;
        for (int k = 0; k < kCount; ++k) i.values.set (kIds[k], f.v[k]);
        list.push_back (std::move (i));
    }
    auto files = folder().findChildFiles (juce::File::findFiles, false, "*.mare");
    files.sort();
    for (const auto& file : files)
    {
        const auto xml = juce::parseXML (file);
        if (xml == nullptr || ! xml->hasTagName ("MARE_PRESET")) continue; // arquivo estranho ou quebrado: ignora
        Item i;
        i.name = file.getFileNameWithoutExtension();
        i.factory = false;
        i.file = file;
        for (const auto* id : kIds)
            if (xml->hasAttribute (id)) i.values.set (id, (float) xml->getDoubleAttribute (id));
        list.push_back (std::move (i));
    }
}

juce::NamedValueSet Presets::capture() const
{
    juce::NamedValueSet v;
    for (const auto* id : kIds) v.set (id, state.getRawParameterValue (id)->load());
    return v;
}

juce::String Presets::currentName() const { return state.state.getProperty (kName, "Default").toString(); }

int Presets::current() const
{
    const auto name = currentName();
    const bool factory = state.state.getProperty (kFactory, true);
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].factory == factory && list[i].name == name) return (int) i;
    return -1;
}

bool Presets::modified() const
{
    const int i = current();
    if (i < 0) return true;
    for (const auto& v : list[(size_t) i].values)
    {
        const auto* p = state.getParameter (v.name.toString());
        const float now = p->getValue(), then = p->convertTo0to1 ((float) v.value);
        if (std::abs (now - then) > 0.002f) return true;
    }
    return false;
}

void Presets::remember (const Item& i)
{
    state.state.setProperty (kName, i.name, nullptr);
    state.state.setProperty (kFactory, i.factory, nullptr);
}

void Presets::load (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
    const auto& item = list[(size_t) index];
    for (const auto& v : item.values)
    {
        auto* p = state.getParameter (v.name.toString());
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) v.value));
        p->endChangeGesture();
    }
    remember (item);
}

void Presets::step (int delta)
{
    const int n = (int) list.size(), now = current();
    load (now < 0 ? 0 : (now + delta + n) % n);
}

juce::String Presets::cleanName (const juce::String& s)
{
    return juce::File::createLegalFileName (s).trim().trimCharactersAtStart (".").substring (0, 24).trim();
}

juce::String Presets::freeName (const juce::String& wish) const
{
    const auto taken = [this] (const juce::String& n)
    {
        for (const auto& i : list) if (i.name.equalsIgnoreCase (n)) return true;
        return false;
    };
    const auto base = wish.trimCharactersAtEnd ("0123456789").trim();
    auto name = wish;
    for (int k = 2; taken (name); ++k) name = base.substring (0, 20) + " " + juce::String (k);
    return name;
}

bool Presets::saveAs (const juce::String& wish)
{
    const auto name = cleanName (wish);
    if (name.isEmpty() || folder().createDirectory().failed()) return false;
    juce::XmlElement xml ("MARE_PRESET");
    xml.setAttribute ("version", 1);
    for (const auto& v : capture()) xml.setAttribute (v.name, (double) v.value);
    if (! xml.writeTo (folder().getChildFile (name + ".mare"))) return false;
    refresh();
    for (const auto& i : list) if (! i.factory && i.name == name) { remember (i); return true; }
    return false;
}

bool Presets::save()
{
    const int i = current();
    return i >= 0 && ! list[(size_t) i].factory && saveAs (list[(size_t) i].name);
}

bool Presets::removeCurrent()
{
    const int i = current();
    if (i < 0 || list[(size_t) i].factory) return false;
    const auto file = list[(size_t) i].file;
    if (! file.moveToTrash() && ! file.deleteFile()) return false;
    refresh(); // o som fica como esta, so o arquivo sai
    return true;
}
