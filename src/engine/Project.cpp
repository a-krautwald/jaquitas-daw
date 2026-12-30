#include "Project.h"

#include <algorithm>
#include <string_view>

namespace house
{
namespace
{
/** x is a hit, X an accented one. */
std::array<Hit, numSteps> hits (const char* text)
{
    std::array<Hit, numSteps> row {};
    for (std::size_t i = 0; i < row.size() && text[i] != 0; ++i)
        row[i] = text[i] == 'X' ? Hit::accent : text[i] == 'x' ? Hit::normal : Hit::off;
    return row;
}

/** Digits are notes. The marks below them are a for an accent, s for a slide and b for both. */
NoteLoop notes (std::string_view text, std::string_view marks = {})
{
    NoteLoop loop {};
    for (std::size_t i = 0; i < loop.size() && i < text.size(); ++i)
        if (const auto mark = i < marks.size() ? marks[i] : '.'; text[i] >= '0' && text[i] <= '7')
            loop[i] = { static_cast<std::int8_t> (text[i] - '0'), mark == 'a' || mark == 'b', mark == 's' || mark == 'b' };
    return loop;
}

constexpr auto four = "X...x...X...x...", none = "................";

Project classicHouse()
{
    Project project;
    auto& s = project.settings;
    //                    kick          clap                       snare                      closed hat                 open hat                   percussion
    s.drumLoops[0].hits = { hits (four), hits ("....x.......x..."), hits (none), hits ("x.x.x.x.x.x.x.x."), hits ("..X...X...X...X."), hits (none) };
    s.drumLoops[1].hits = { hits (four), hits ("....x.......x..."), hits (".......x.x......"), hits ("xxXxxxXxxxXxxxXx"), hits ("..x...x...x...x."), hits ("...x..x....x..x.") };
    s.drumLoops[2].hits = { hits (four), hits (none), hits (none), hits ("..x...x...x...x."), hits (none), hits ("...........x....") };
    s.drumLoops[3].hits = { hits (four), hits ("....X.......X..."), hits ("....x.......x..x"), hits ("xx.xxx.xxx.xxx.x"), hits ("..X...X...X...X."), hits ("x..x..x...x.x...") };

    s.noteLoops[bassPart] = { notes ("..0...0...0...4.", "..a.......a....."),
                              notes ("0.00.0.00.0030.0", "a......a....s..."),
                              notes ("0.....0...3.....", "a.........s....."),
                              notes ("0070.40700730.67", "a.b..a.s..b...as") };
    s.noteLoops[leadPart] = { notes ("0..0..0.....0...", "a..............."),
                              notes ("..0..0....5..6..", "..a.......a....."),
                              notes ("0..............."),
                              notes ("0.0..3.0..5.4.3.", "a....a....a.....") };
    s.noteLoops[samplerPart] = { notes ("0..............."),
                                 notes ("....0.....2....."),
                                 notes ("0..0..0.0..2..0."),
                                 notes ("0.0.0.0.00002222") };

    s.drums[kick].level = 0.85f;
    s.drums[clap].level = 0.7f;
    s.drums[snare].level = 0.6f;
    s.drums[closedHat].level = 0.5f;
    s.drums[openHat].level = 0.55f;
    s.drums[percussion].level = 0.5f;
    s.channels[leadPart].level = 0.65f;
    s.channels[leadPart].echo = 0.35f;
    s.channels[leadPart].room = 0.35f;
    s.channels[samplerPart].level = 0.65f;
    s.channels[samplerPart].echo = 0.3f;
    s.channels[samplerPart].room = 0.35f;
    s.song = makeSong (0);
    return project;
}

Project deepHouse()
{
    auto project = classicHouse();
    auto& s = project.settings;
    s.bpm = 121.0f;
    s.swing = 0.4f;
    s.kit = kit707;
    s.drumLoops[0].hits = { hits (four), hits ("....x.......x..."), hits (none), hits ("..x...x...x..xx."), hits (none), hits ("x.xxx.xxx.xxx.xx") };
    s.drumLoops[1].hits = { hits (four), hits ("....x.......x..."), hits (".......x..x....."), hits ("x.xxx.xxx.xxx.xx"), hits ("..X...X...X...X."), hits (none) };
    s.drumLoops[2].hits = { hits (four), hits (none), hits (none), hits (none), hits (none), hits ("x.xxx.xxx.xxx.xx") };
    s.noteLoops[bassPart] = { notes ("0.....0..0..4...", "a..............."),
                              notes ("0..0..0...3..34.", "a.........s....."),
                              notes ("0.........3....."),
                              notes ("0..07..0..3.3.6.", "a...a...........") };
    s.noteLoops[leadPart] = { notes ("0.....0.....3...", "a..............."),
                              notes ("0..0....3..3....", "a.......a......."),
                              notes ("0.........3....."),
                              notes ("0..0..3...4..3..", "a.....a...a.....") };
    s.bass = { 0, 0.3f, 0.2f, 0.35f, 0.6f };
    s.lead = { LeadSound::keys, true, 0.35f, 0.55f };
    s.lead.chorus = 0.5f;
    s.channels[leadPart].room = 0.45f;
    s.song = makeSong (1);
    return project;
}

Project acidHouse()
{
    auto project = classicHouse();
    auto& s = project.settings;
    s.bpm = 126.0f;
    s.swing = 0.1f;
    s.kit = kit808;
    s.noteLoops[bassPart] = { notes ("0.70.0.00.7030.6", "a.b....a..b...as"),
                              notes ("0000700037000060", "a...b...ss..a.s."),
                              notes ("0..0...0..3....."),
                              notes ("0770407007306767", "ab.s.a.b..s.a.bs") };
    s.bass = { BassSound::saw, 0.28f, 0.8f, 0.6f, 0.3f };
    s.bass.drive = 0.35f;
    s.lead = { LeadSound::organ, true, 0.5f, 0.2f };
    s.channels[bassPart].echo = 0.12f;
    s.pump = 0.3f;
    s.song = makeSong (2);
    return project;
}

Project chicagoJack()
{
    auto project = classicHouse();
    auto& s = project.settings;
    s.bpm = 122.0f;
    s.swing = 0.15f;
    s.kit = kit707;
    s.drumLoops[0].hits = { hits (four), hits ("....X.......X..."), hits (none), hits ("x.x.x.x.x.x.x.x."), hits (none), hits ("x..x..x..x..x.x.") };
    s.drumLoops[1].hits = { hits ("X...x...X...x.x."), hits ("....X.......X..."), hits ("..x....x..x....x"), hits ("xxxxxxxxxxxxxxxx"), hits ("..x...x...x...x."), hits (none) };
    s.drumLoops[2].hits = { hits (four), hits (none), hits ("..x..x....x..x.."), hits (none), hits (none), hits ("x..x..x..x..x.x.") };
    s.drumLoops[3].hits = { hits ("X...x...X...x.xx"), hits ("....X.......X..x"), hits ("..x..x....x..xxx"), hits ("x.xxx.xxx.xxx.xx"), hits ("..X...X...X...X."), hits ("x..x..x..x..x.x.") };
    s.noteLoops[bassPart] = { notes ("0..0..0...6.0...", "a.....a........."),
                              notes ("0.70.07.0.70.67.", "a.....a.a.....a."),
                              notes ("0...0...0...6..."),
                              notes ("0.70.07.3.73.46.", "a.....a.a.....a.") };
    s.noteLoops[samplerPart] = { notes ("0..............."),
                                 notes ("0.0.0...0.0.0..."),
                                 notes ("0.0.02..0.0.0246", "a.......a......."),
                                 notes ("0000000001234567") };
    s.bass = { 0, 0.45f, 0.45f, 0.6f, 0.3f };
    s.lead = { LeadSound::organ, true, 0.45f, 0.2f };
    s.sampler.chops = true;
    s.channels[leadPart].echo = 0.2f;
    s.song = makeSong (2);
    return project;
}

Project discoHouse()
{
    auto project = classicHouse();
    auto& s = project.settings;
    s.bpm = 126.0f;
    s.swing = 0.2f;
    s.pump = 0.7f;
    s.drumLoops[0].hits = { hits (four), hits ("....X.......X..."), hits (none), hits ("x.x.x.x.x.x.x.x."), hits ("..X...X...X...X."), hits (none) };
    s.drumLoops[1].hits = { hits (four), hits ("....X.......X..."), hits (none), hits ("xxxxxxxxxxxxxxxx"), hits ("..X...X...X...X."), hits ("x.xxx.xxx.xxx.xx") };
    s.noteLoops[bassPart] = { notes ("0.7.0.7.0.7.6.7.", "a...a...a...a..."),
                              notes ("0.7.0.7.3.3.4.4.", "a...a...a...a..."),
                              notes ("..0...0...0...0."),
                              notes ("0.70.7073.734.46", "a...a...a...a...") };
    s.noteLoops[leadPart] = { notes ("0..0..0.3..3..4.", "a.......a......."),
                              notes ("0..0.0..3..3.4..", "a.......a......."),
                              notes ("0.......3......."),
                              notes ("0.00.0.03.33.4.4", "a.......a.......") };
    s.bass = { 0, 0.5f, 0.2f, 0.45f, 0.35f };
    s.lead = { LeadSound::keys, true, 0.65f, 0.3f };
    s.lead.chorus = 0.35f;
    s.song = makeSong (0);
    return project;
}
} // namespace

Project makeTemplate (int index)
{
    switch (index)
    {
        case 1:  return deepHouse();
        case 2:  return acidHouse();
        case 3:  return chicagoJack();
        case 4:  return discoHouse();
        default: return classicHouse();
    }
}

Project makeBlank()
{
    auto project = classicHouse(); // for its mix
    auto& s = project.settings;
    s.drumLoops = {};
    s.noteLoops = {};
    s.on.fill (true);
    s.song = Settings::silence();
    return project;
}

//==============================================================================
Song makeSong (int shape)
{
    // One character for every eight bars
    using Rows = std::array<std::string_view, numParts>;
    const Rows rows = shape == 1 ? Rows { "22200011110.033331111022", // drums
                                          "....000022.1111111111..", // bass
                                          "......0000222.1133110...", // lead
                                          "..............1.0.1....." } // sampler
                      : shape == 2 ? Rows { "00113333..113333002",
                                            "01113333..11333311.",
                                            "..000011220011330..",
                                            "...1..0..3..0.1...." }
                                   : Rows { "22001133330..23333333002",
                                            "....001111....11111111..",
                                            "......0011222.110011....",
                                            ".....1..0..13.0..1.0...." };
    auto song = Settings::silence();
    for (std::size_t part = 0; part < rows.size(); ++part)
        for (std::size_t bar = 0; bar < numBars; ++bar)
        {
            const auto phrase = bar / barsInPhrase;
            if (phrase >= rows[part].size())
                break;
            if (const auto c = rows[part][phrase]; c != '.')
                song[part][bar] = static_cast<std::int8_t> (c - '0');
        }

    // The drums hold their breath for a bar before a chorus.
    const auto phrases = phrasesOf (song);
    for (std::size_t p = 0; p + 1 < phrases.size(); ++p)
        if (phrases[p] != Phrase::chorus && phrases[p + 1] == Phrase::chorus)
            song[drumPart][(p + 1) * barsInPhrase - 1] = -1;
    return song;
}

int lengthOf (const Song& song)
{
    for (int bar = numBars; bar > 0; --bar)
        for (const auto& part : song)
            if (part[static_cast<std::size_t> (bar - 1)] >= 0)
                return bar;
    return 0;
}

std::array<Phrase, numPhrases> phrasesOf (const Song& song)
{
    std::array<Phrase, numPhrases> phrases {};
    const auto used = static_cast<std::size_t> ((lengthOf (song) + barsInPhrase - 1) / barsInPhrase);
    std::size_t firstChorus = used, lastChorus = 0;
    std::array<int, numPhrases> parts {};
    std::array<bool, numPhrases> hasDrums {};
    for (std::size_t p = 0; p < used; ++p)
    {
        for (std::size_t part = 0; part < song.size(); ++part)
        {
            const auto start = song[part].begin() + static_cast<std::ptrdiff_t> (p * barsInPhrase);
            const auto plays = std::count_if (start, start + barsInPhrase, [] (auto loop) { return loop >= 0; }) >= barsInPhrase / 2;
            parts[p] += plays ? 1 : 0;
            hasDrums[p] = hasDrums[p] || (part == drumPart && plays);
        }
        if (hasDrums[p] && parts[p] >= 3)
        {
            firstChorus = std::min (firstChorus, p);
            lastChorus = p;
        }
    }
    for (std::size_t p = 0; p < used; ++p)
        phrases[p] = hasDrums[p] && parts[p] >= 3     ? Phrase::chorus
                     : p > lastChorus && lastChorus > 0 ? Phrase::outro
                     : p < firstChorus && parts[p] < 2  ? Phrase::intro
                     : hasDrums[p]                      ? Phrase::up
                                                        : Phrase::down;
    return phrases;
}

//==============================================================================
void clear (Settings& s, Part part, int loop)
{
    if (part == drumPart)
        s.drumLoops[static_cast<std::size_t> (loop)] = {};
    else
        s.noteLoops[part][static_cast<std::size_t> (loop)] = {};
}

void surprise (Settings& s, Part part, int loop, std::uint32_t seed)
{
    auto state = seed * 2654435761u + 1013904223u;
    const auto random = [&state]
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<float> (state >> 8) / 16777216.0f;
    };
    const auto pick = [&random] (std::initializer_list<int> from) { return static_cast<std::int8_t> (*(from.begin() + static_cast<int> (random() * static_cast<float> (from.size())))); };

    if (part == drumPart)
    {
        DrumLoop d;
        const auto busy = 0.15f + 0.6f * random();
        for (std::size_t i = 0; i < numSteps; ++i)
        {
            const auto put = [&] (Drum drum, float chance, float accents = 0.0f)
            {
                if (random() < chance)
                    d.hits[drum][i] = random() < accents ? Hit::accent : Hit::normal;
            };
            put (kick, i % 4 == 0 ? 1.0f : i == 15 ? 0.2f : 0.0f, i % 8 == 0 ? 1.0f : 0.0f);
            put (clap, i % 8 == 4 ? 1.0f : 0.0f);
            put (snare, i % 4 != 0 ? 0.25f * busy : 0.0f);
            put (closedHat, i % 2 == 0 ? 0.8f : busy, 0.1f);
            put (openHat, i % 4 == 2 ? 0.9f : 0.0f, 0.5f);
            put (percussion, i % 4 != 0 ? 0.5f * busy : 0.0f, 0.2f);
        }
        s.drumLoops[static_cast<std::size_t> (loop)] = d;
        return;
    }

    NoteLoop line {};
    for (std::size_t i = 0; i < numSteps; ++i)
    {
        auto& step = line[i];
        if (part == bassPart)
        {
            // Mostly the root, and mostly out of the kick's way
            if (random() < (i % 4 == 0 ? 0.3f : i % 4 == 2 ? 0.85f : 0.4f))
                step = { pick ({ 0, 0, 0, 0, 7, 4, 2, 6 }), random() < 0.25f, random() < 0.2f };
        }
        else if (part == leadPart)
        {
            if (i == 0 || random() < 0.24f)
                step = { pick ({ 0, 0, 3, 5, 6 }), random() < 0.3f, false };
        }
        else if (i == 0 ? random() < 0.6f : random() < 0.2f)
            step = { s.sampler.chops ? static_cast<std::int8_t> (random() * 7.99f) : pick ({ 0, 0, 0, 2, 4 }), false, false };
    }
    if (part == samplerPart && std::none_of (line.begin(), line.end(), [] (const NoteStep& n) { return n.note >= 0; }))
        line[0].note = 0;
    s.noteLoops[part][static_cast<std::size_t> (loop)] = line;
}
} // namespace house
