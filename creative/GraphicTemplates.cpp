#include "GraphicTemplates.hpp"
#include "media/Codec.hpp"
#include <QRegularExpression>
#include <algorithm>

namespace aureon::creative {
namespace {
struct Recipe {
    const char *id, *name, *group;
    double seconds;
    const char* elements;
};
const Recipe recipes[] = {
    {"title", "Cinematic title", "Titles", 5, R"([
 {"id":"t1","name":"Title","text":"AFTER THE STORM","font":"elegant","weight":400,"size":0.14,"tracking":0.08,"y":0.46,"w":0.86,"h":0.19,"shadow":0.5,
  "in":{"style":"blur","by":"letter","length":1.1,"stagger":0.05},"out":{"style":"blur","length":0.6},"loop":{"style":"drift","amount":0.35}},
 {"id":"line","name":"Line","shape":"line","y":0.585,"w":0.22,"line":0.003,"fill":"@2","in":{"style":"stretch","at":0.7,"length":0.9},"out":{"style":"stretch","length":0.5}},
 {"id":"t2","name":"Subtitle","text":"A film by Sarah Lane","size":0.034,"weight":500,"tracking":0.3,"caps":true,"y":0.65,"shadow":0.5,
  "in":{"style":"fade","by":"letter","at":0.9,"length":0.6,"stagger":0.025},"out":{"style":"fade","length":0.4}}])"},
    {"kinetic", "Kinetic type", "Titles", 3.5, R"([
 {"id":"flash","name":"Accent","shape":"rect","y":0.5,"x":0.5,"w":0.62,"h":0.022,"fill":"@2","angle":-4,"in":{"style":"stretch","at":0.45,"length":0.5},"out":{"style":"stretch","length":0.25}},
 {"id":"t1","name":"First line","text":"MAKE IT","font":"display","weight":900,"size":0.24,"y":0.35,"w":0.92,"angle":-4,"leading":0.95,"shadow":0.4,"caps":true,
  "in":{"style":"pop","by":"word","length":0.5,"stagger":0.16,"ease":"back"},"out":{"style":"left","length":0.3}},
 {"id":"t2","name":"Second line","text":"MOVE","font":"display","weight":900,"size":0.3,"y":0.66,"w":0.92,"angle":-4,"fill":"@2","shadow":0.4,"caps":true,
  "in":{"style":"zoom","by":"letter","at":0.5,"length":0.4,"stagger":0.05,"ease":"out"},"out":{"style":"right","length":0.3},"loop":{"style":"wiggle","amount":0.12,"period":0.6}}])"},
    {"chapter", "Chapter card", "Titles", 4, R"([
 {"id":"t2","name":"Number","text":"1","font":"display","weight":900,"size":0.86,"x":0.5,"y":0.48,"fill":"#00000000","stroke":"@2","line":0.004,"opacity":0.55,
  "in":{"style":"draw","length":1.6,"ease":"inout"},"out":{"style":"fade","length":0.4},"loop":{"style":"drift","amount":0.5}},
 {"id":"t1","name":"Title","text":"The long way home","font":"serif","weight":600,"size":0.11,"y":0.5,"w":0.8,"shadow":0.6,
  "in":{"style":"reveal","by":"word","at":0.45,"length":0.8,"stagger":0.09},"out":{"style":"reveal","length":0.4}}])"},
    {"neon", "Neon sign", "Titles", 4, R"([
 {"id":"t1","name":"Sign","text":"Open late","font":"hand","weight":700,"size":0.2,"y":0.46,"w":0.85,"angle":-3,"glow":1,"fill":"#fff6fb","stroke":"@3","line":0.004,
  "in":{"style":"flicker","by":"letter","length":0.7,"stagger":0.07,"ease":"linear"},"out":{"style":"flicker","length":0.4,"ease":"linear"}},
 {"id":"line","name":"Tube","shape":"path","path":"M 0 0.6 C 0.25 0 0.7 1.2 1 0.35","x":0.5,"y":0.64,"w":0.5,"h":0.08,"fill":"@2","line":0.008,"glow":0.9,
  "in":{"style":"draw","at":0.6,"length":0.8,"ease":"inout"},"out":{"style":"fade","length":0.3}},
 {"id":"t2","name":"Small line","text":"every night","size":0.05,"font":"round","weight":600,"tracking":0.2,"y":0.75,"fill":"@2","glow":0.7,
  "in":{"style":"flicker","at":1.1,"length":0.4,"ease":"linear"},"out":{"style":"fade","length":0.3}}])"},
    {"decoder", "Decoder", "Titles", 4, R"([
 {"id":"t1","name":"Message","text":"SIGNAL FOUND","font":"mono","weight":700,"size":0.11,"tracking":0.06,"y":0.47,"w":0.88,"fill":"@2","glow":0.45,"caps":true,
  "in":{"style":"scramble","by":"letter","length":0.9,"stagger":0.07,"ease":"linear"},"out":{"style":"scramble","by":"letter","length":0.3,"stagger":0.02,"ease":"linear"}},
 {"id":"scan","name":"Scan line","shape":"rect","x":0.5,"y":0.47,"w":0.003,"h":0.2,"fill":"@1","glow":0.8,"in":{"style":"grow","length":0.2},"out":{"style":"fade","length":0.2},
  "keys":[{"prop":"x","at":0,"value":0.1},{"prop":"x","at":1.5,"value":0.9,"ease":"inout"},{"prop":"opacity","at":1.5,"value":1},{"prop":"opacity","at":1.8,"value":0}]},
 {"id":"t2","name":"Detail","text":"47.6062° N  122.3321° W","font":"mono","weight":400,"size":0.034,"y":0.58,"tracking":0.05,"opacity":0.85,
  "in":{"style":"type","at":0.9,"length":0.05,"stagger":0.03,"ease":"linear"},"out":{"style":"fade","length":0.25}}])"},
    {"quote", "Quote", "Titles", 5.5, R"([
 {"id":"mark","name":"Quote mark","text":"“","font":"elegant","weight":700,"size":0.46,"x":0.5,"y":0.36,"fill":"@2","opacity":0.9,"in":{"style":"drop","length":0.8},"out":{"style":"fade","length":0.3}},
 {"id":"t1","name":"Quote","text":"We never meant to stay this long.","font":"serif","italic":true,"weight":500,"size":0.085,"y":0.52,"w":0.7,"leading":1.25,"shadow":0.6,
  "in":{"style":"blur","by":"word","at":0.3,"length":0.7,"stagger":0.11},"out":{"style":"fade","length":0.4}},
 {"id":"t2","name":"Who said it","text":"Anna, 1974","size":0.036,"weight":600,"tracking":0.18,"caps":true,"y":0.74,"fill":"@2","shadow":0.5,"in":{"style":"rise","at":1.3,"length":0.6},"out":{"style":"fade","length":0.3}}])"},
    {"name", "Name line", "Names", 4.5, R"([
 {"id":"bar","name":"Bar","shape":"rect","align":"left","x":0.065,"y":0.825,"w":0.0045,"h":0.125,"fill":"@2","in":{"style":"grow","length":0.6},"out":{"style":"grow","length":0.35}},
 {"id":"t1","name":"Name","text":"Maya Torres","align":"left","x":0.083,"y":0.798,"w":0.6,"size":0.068,"weight":700,"shadow":0.55,
  "in":{"style":"reveal","by":"letter","at":0.2,"length":0.6,"stagger":0.022},"out":{"style":"reveal","at":0.1,"length":0.3}},
 {"id":"t2","name":"Role","text":"Wildlife photographer","align":"left","x":0.084,"y":0.863,"w":0.6,"size":0.032,"weight":600,"tracking":0.12,"caps":true,"fill":"@2","shadow":0.55,
  "in":{"style":"left","at":0.55,"length":0.6},"out":{"style":"fade","at":0.1,"length":0.25}}])"},
    {"glass", "Glass plate", "Names", 4.5, R"([
 {"id":"plate","name":"Glass","shape":"rect","align":"left","x":0.055,"y":0.82,"w":0.44,"h":0.165,"radius":0.03,"fill":"#66131820","glass":1,"stroke":"#40ffffff","line":0.0015,"shadow":0.35,
  "in":{"style":"wipe","length":0.7},"out":{"style":"wipe","length":0.4}},
 {"id":"dot","name":"Dot","shape":"ellipse","x":0.09,"y":0.82,"w":0.05,"fill":"@2","fill2":"@3","slant":45,"in":{"style":"pop","at":0.3,"length":0.5,"ease":"back"},"out":{"style":"pop","length":0.3},"loop":{"style":"pulse","amount":0.5,"period":2.4}},
 {"id":"t1","name":"Name","text":"Maya Torres","align":"left","x":0.125,"y":0.795,"w":0.35,"size":0.054,"weight":700,"in":{"style":"rise","by":"word","at":0.35,"length":0.6,"stagger":0.08},"out":{"style":"fade","length":0.25}},
 {"id":"t2","name":"Role","text":"Wildlife photographer","align":"left","x":0.125,"y":0.852,"w":0.35,"size":0.032,"weight":500,"opacity":0.8,"in":{"style":"rise","at":0.55,"length":0.6},"out":{"style":"fade","length":0.25}}])"},
    {"place", "Place and time", "Names", 4.5, R"([
 {"id":"pin","name":"Pin","shape":"path","path":"M 0.5 1 C 0.5 1 0.05 0.6 0.05 0.36 C 0.05 0.1 0.26 0 0.5 0 C 0.74 0 0.95 0.1 0.95 0.36 C 0.95 0.6 0.5 1 0.5 1 Z","x":0.083,"y":0.125,"w":0.028,"h":0.08,"fill":"@2","shadow":0.5,"in":{"style":"drop","length":0.8,"ease":"bounce"},"out":{"style":"fade","length":0.3}},
 {"id":"eye","name":"Pin hole","shape":"ellipse","x":0.083,"y":0.113,"w":0.016,"fill":"@0","in":{"style":"pop","at":0.6,"length":0.3},"out":{"style":"fade","length":0.2}},
 {"id":"t1","name":"Place","text":"Reykjavík, Iceland","align":"left","x":0.112,"y":0.108,"w":0.6,"size":0.056,"weight":700,"shadow":0.6,"in":{"style":"type","at":0.4,"length":0.05,"stagger":0.045,"ease":"linear"},"out":{"style":"fade","length":0.3}},
 {"id":"t2","name":"Time","text":"5:42 AM  ·  −8°","align":"left","x":0.113,"y":0.163,"w":0.6,"font":"mono","size":0.03,"weight":500,"fill":"@2","shadow":0.6,"in":{"style":"type","at":1.2,"length":0.05,"stagger":0.035,"ease":"linear"},"out":{"style":"fade","length":0.3}}])"},
    {"social", "Social handle", "Names", 4, R"([
 {"id":"t1","name":"Handle","text":"mayaoutside","align":"left","x":0.127,"y":0.86,"w":0.34,"size":0.046,"weight":700,"box":"@0","pad":0.9,"radius":0.06,"in":{"style":"reveal","by":"letter","at":0.3,"length":0.5,"stagger":0.02},"out":{"style":"fade","length":0.2}},
 {"id":"disc","name":"Disc","shape":"ellipse","x":0.088,"y":0.86,"w":0.1,"fill":"@2","fill2":"@3","slant":45,"in":{"style":"spin","length":0.6},"out":{"style":"pop","length":0.3}},
 {"id":"at","name":"Sign","text":"@","x":0.088,"y":0.857,"size":0.06,"weight":800,"fill":"@0","in":{"style":"spin","length":0.6},"out":{"style":"pop","length":0.3}}])"},
    {"callout", "Callout", "Names", 4, R"([
 {"id":"ring","name":"Circle","shape":"ring","x":0.38,"y":0.55,"w":0.17,"line":0.005,"fill":"@2","glow":0.3,"in":{"style":"draw","length":0.7,"ease":"inout"},"out":{"style":"draw","length":0.35}},
 {"id":"lead","name":"Line","shape":"path","path":"M 0 1 L 0.3 0 L 1 0","x":0.545,"y":0.40,"w":0.22,"h":0.18,"fill":"@2","line":0.005,"in":{"style":"draw","at":0.5,"length":0.6,"ease":"inout"},"out":{"style":"draw","length":0.35}},
 {"id":"t1","name":"Label","text":"Hand-forged edge","align":"left","x":0.505,"y":0.265,"w":0.42,"size":0.052,"weight":700,"shadow":0.6,"in":{"style":"reveal","at":0.9,"length":0.5},"out":{"style":"fade","length":0.25}},
 {"id":"t2","name":"Detail","text":"62 layers of steel","align":"left","x":0.505,"y":0.345,"w":0.42,"size":0.034,"weight":500,"opacity":0.9,"shadow":0.6,"in":{"style":"fade","at":1.2,"length":0.5},"out":{"style":"fade","length":0.25}}])"},
    {"counter", "Counter ring", "Data", 4.5, R"([
 {"id":"back","name":"Track","shape":"ring","y":0.46,"w":0.5,"line":0.022,"fill":"#33ffffff","in":{"style":"fade","length":0.5},"out":{"style":"fade","length":0.3}},
 {"id":"ring","name":"Ring","shape":"ring","y":0.46,"w":0.5,"line":0.022,"fill":"@2","glow":0.35,"out":{"style":"fade","length":0.3},"keys":[{"prop":"value","at":0.2,"value":0},{"prop":"value","at":2,"value":0.87,"ease":"out"}]},
 {"id":"n","name":"Number","text":"{n}%","y":0.455,"size":0.16,"font":"display","weight":800,"from":0,"to":87,"counting":1.8,"shadow":0.3,"in":{"style":"fade","at":0.2,"length":0.4},"out":{"style":"fade","length":0.3}},
 {"id":"t1","name":"Label","text":"of the reef came back","y":0.80,"w":0.8,"size":0.052,"weight":600,"shadow":0.6,"in":{"style":"rise","by":"word","at":0.8,"length":0.6,"stagger":0.07},"out":{"style":"fade","length":0.3}}])"},
    {"bars", "Bar chart", "Data", 5, R"([
 {"id":"plate","name":"Plate","shape":"rect","y":0.5,"w":0.62,"h":0.7,"radius":0.03,"fill":"#b3101418","glass":1,"in":{"style":"fade","length":0.5},"out":{"style":"fade","length":0.35}},
 {"id":"t1","name":"Heading","text":"Visitors each season","align":"left","x":0.225,"y":0.225,"w":0.5,"size":0.05,"weight":700,"in":{"style":"reveal","at":0.2,"length":0.6},"out":{"style":"fade","length":0.25}},
 {"id":"b1","name":"Bar 1","shape":"rect","x":0.285,"y":0.6575,"w":0.075,"h":0.185,"radius":0.008,"fill":"@4","in":{"style":"grow","at":0.4,"length":0.8},"out":{"style":"grow","length":0.3}},
 {"id":"b2","name":"Bar 2","shape":"rect","x":0.428,"y":0.61,"w":0.075,"h":0.28,"radius":0.008,"fill":"@4","in":{"style":"grow","at":0.55,"length":0.8},"out":{"style":"grow","length":0.3}},
 {"id":"b3","name":"Bar 3","shape":"rect","x":0.571,"y":0.565,"w":0.075,"h":0.37,"radius":0.008,"fill":"@4","in":{"style":"grow","at":0.7,"length":0.8},"out":{"style":"grow","length":0.3}},
 {"id":"b4","name":"Bar 4","shape":"rect","x":0.714,"y":0.53,"w":0.075,"h":0.44,"radius":0.008,"fill":"@2","glow":0.4,"in":{"style":"grow","at":0.85,"length":0.8},"out":{"style":"grow","length":0.3}},
 {"id":"base","name":"Base","shape":"line","y":0.752,"w":0.54,"line":0.002,"fill":"#80ffffff","in":{"style":"stretch","at":0.2,"length":0.6},"out":{"style":"fade","length":0.3}},
 {"id":"t2","name":"Label 1","text":"Winter","x":0.285,"y":0.79,"w":0.13,"size":0.028,"weight":600,"in":{"style":"fade","at":0.7,"length":0.4},"out":{"style":"fade","length":0.2}},
 {"id":"t3","name":"Label 2","text":"Spring","x":0.428,"y":0.79,"w":0.13,"size":0.028,"weight":600,"in":{"style":"fade","at":0.85,"length":0.4},"out":{"style":"fade","length":0.2}},
 {"id":"t4","name":"Label 3","text":"Summer","x":0.571,"y":0.79,"w":0.13,"size":0.028,"weight":600,"in":{"style":"fade","at":1.0,"length":0.4},"out":{"style":"fade","length":0.2}},
 {"id":"t5","name":"Label 4","text":"Autumn","x":0.714,"y":0.79,"w":0.13,"size":0.028,"weight":600,"in":{"style":"fade","at":1.15,"length":0.4},"out":{"style":"fade","length":0.2}}])"},
    {"countdown", "Countdown", "Data", 3, R"([
 {"id":"ring","name":"Sweep","shape":"ring","y":0.5,"w":0.62,"line":0.012,"fill":"@2","keys":[{"prop":"value","at":0,"value":1},{"prop":"value","at":0.95,"value":0,"ease":"linear"},{"prop":"value","at":1,"value":1},{"prop":"value","at":1.95,"value":0,"ease":"linear"},{"prop":"value","at":2,"value":1},{"prop":"value","at":3,"value":0,"ease":"linear"}]},
 {"id":"t1","name":"First","text":"3","y":0.5,"size":0.42,"font":"display","weight":900,"shadow":0.4,"in":{"style":"zoom","length":0.25},"keys":[{"prop":"opacity","at":0.9,"value":1},{"prop":"opacity","at":1,"value":0}]},
 {"id":"t2","name":"Second","text":"2","y":0.5,"size":0.42,"font":"display","weight":900,"shadow":0.4,"in":{"style":"zoom","at":1,"length":0.25},"keys":[{"prop":"opacity","at":1.9,"value":1},{"prop":"opacity","at":2,"value":0}]},
 {"id":"t3","name":"Third","text":"1","y":0.5,"size":0.42,"font":"display","weight":900,"fill":"@2","shadow":0.4,"in":{"style":"zoom","at":2,"length":0.25},"out":{"style":"zoom","length":0.2}}])"},
    {"news", "News strip", "Data", 6, R"([
 {"id":"strip","name":"Strip","shape":"rect","align":"left","x":0,"y":0.9,"w":1,"h":0.085,"fill":"@0","opacity":0.92,"in":{"style":"stretch","length":0.6},"out":{"style":"stretch","length":0.35}},
 {"id":"t2","name":"Story","text":"Snow closes the mountain road until Sunday morning","align":"left","x":0.235,"y":0.899,"w":0.74,"size":0.042,"weight":600,"in":{"style":"reveal","by":"word","at":0.5,"length":0.5,"stagger":0.05},"out":{"style":"fade","length":0.25}},
 {"id":"tag","name":"Tag","shape":"path","path":"M 0 0 L 1 0 L 0.9 1 L 0 1 Z","align":"left","x":0,"y":0.9,"w":0.215,"h":0.085,"fill":"@2","in":{"style":"left","length":0.5},"out":{"style":"left","length":0.35}},
 {"id":"t1","name":"Tag","text":"LIVE","x":0.1,"y":0.899,"w":0.16,"size":0.046,"weight":900,"fill":"@0","tracking":0.08,"caps":true,"in":{"style":"reveal","at":0.25,"length":0.5},"out":{"style":"fade","length":0.2}}])"},
    {"party", "Celebration", "Mood", 4, R"([
 {"id":"paper","name":"Confetti","shape":"particles","kind":"confetti","amount":170,"fill":"@2"},
 {"id":"t1","name":"Message","text":"WE DID IT!","font":"display","weight":900,"size":0.2,"y":0.47,"w":0.9,"shadow":0.55,"in":{"style":"pop","by":"letter","at":0.1,"length":0.6,"stagger":0.05,"ease":"elastic"},"out":{"style":"pop","length":0.3},"loop":{"style":"wave","amount":0.25,"period":1.6}}])"},
    {"dust", "Light and dust", "Mood", 8, R"([
 {"id":"leak","name":"Light leak","shape":"ellipse","x":0.92,"y":0.1,"w":0.75,"fill":"@2","soft":0.7,"blend":"screen","opacity":0.6,"in":{"style":"fade","length":2},"out":{"style":"fade","length":1.5},"loop":{"style":"drift","amount":2}},
 {"id":"dust","name":"Dust","shape":"particles","kind":"dust","amount":110,"fill":"#fff1d6","blend":"screen","in":{"style":"fade","length":1.2},"out":{"style":"fade","length":1}}])"},
    {"endcard", "End card", "Mood", 6, R"([
 {"id":"back","name":"Background","shape":"rect","w":1.02,"h":1.02,"fill":"@0","fill2":"#f2000000","slant":60,"in":{"style":"fade","length":0.7},"out":{"style":"fade","length":0.6}},
 {"id":"soft","name":"Soft light","shape":"particles","kind":"bokeh","amount":26,"fill":"@2","opacity":0.4,"in":{"style":"fade","length":1.2},"out":{"style":"fade","length":0.4}},
 {"id":"t1","name":"Thank you","text":"Thanks for watching","font":"serif","weight":600,"size":0.12,"y":0.42,"w":0.86,"in":{"style":"reveal","by":"word","at":0.4,"length":0.8,"stagger":0.12},"out":{"style":"fade","length":0.4}},
 {"id":"t2","name":"Button","text":"Subscribe for part two","size":0.042,"weight":700,"y":0.63,"fill":"@0","box":"@2","radius":0.06,"pad":0.7,"in":{"style":"pop","at":1.1,"length":0.6,"ease":"back"},"out":{"style":"pop","length":0.3},"loop":{"style":"pulse","amount":0.3,"period":1.8}}])"},
};
QByteArray wrapped(const Recipe& recipe) {
    return "{\"name\":\"" + QByteArray(recipe.name) + "\",\"elements\":" + recipe.elements + "}";
}
bool isSlot(const media::Element& e) {
    return e.id.size() == 2 && e.id[0] == 't' && e.id[1].isDigit();
}
} // namespace
int GraphicTemplate::wordCount() const {
    return int(std::ranges::count_if(scene.elements, isSlot));
}
const QList<GraphicPalette>& graphicPalettes() {
    static const QList<GraphicPalette> palettes{
        {"gold", "Gold", {"#12151c", "#ffffff", "#efc470", "#ff916e", "#8d97a8"}},
        {"mint", "Mint", {"#0d1b1a", "#f4fffb", "#83e2cc", "#7cc4ff", "#5f8f88"}},
        {"coral", "Coral", {"#1d1216", "#fff7f2", "#ff7d5c", "#ffc46b", "#a87b77"}},
        {"neon", "Neon", {"#0b0718", "#ffffff", "#2ee6ff", "#ff3fb4", "#7a5cff"}},
        {"noir", "Noir", {"#0c0c0d", "#ffffff", "#ffffff", "#b9bcc4", "#6c7079"}},
        {"red", "Signal", {"#14090a", "#ffffff", "#ff3b3b", "#ffb03b", "#8f7a7a"}},
        {"forest", "Forest", {"#10180f", "#fbf7ea", "#b8d977", "#e9b765", "#7c8f6c"}},
        {"paper", "Paper", {"#f7f3ea", "#1a1712", "#c8452d", "#2f5d62", "#a59d8d"}},
    };
    return palettes;
}
const QList<GraphicTemplate>& graphicTemplates() {
    static const auto all = [] {
        QList<GraphicTemplate> result;
        for (const auto& recipe : recipes) {
            auto scene = media::readScene(wrapped(recipe));
            scene.palette = graphicPalettes().first().colors;
            result << GraphicTemplate{recipe.id, recipe.name, recipe.group, recipe.seconds, scene};
        }
        return result;
    }();
    return all;
}
namespace {
const GraphicTemplate& chosen(const QString& id) {
    const auto& all = graphicTemplates();
    const auto it = std::ranges::find(all, id, &GraphicTemplate::id);
    media::ensure(it != all.end(), "Choose a graphic from the list.");
    return *it;
}
} // namespace
double templateSeconds(const QString& id) {
    return chosen(id).seconds;
}
media::Scene filledTemplate(const QString& id, const QStringList& words, const QString& palette, bool tall) {
    auto scene = chosen(id).scene;
    const auto& palettes = graphicPalettes();
    if (const auto it = std::ranges::find(palettes, palette, &GraphicPalette::id); it != palettes.end())
        scene.palette = it->colors;
    auto& parts = scene.elements;
    if (std::ranges::any_of(words, [](const QString& text) { return !text.trimmed().isEmpty(); })) {
        for (auto& e : parts)
            if (isSlot(e))
                e.text = words.value(e.id[1].digitValue() - 1).trimmed().left(300);
        parts.removeIf([](const media::Element& e) { return isSlot(e) && e.text.isEmpty(); });
        scene.name = words.first().trimmed().isEmpty() ? scene.name : words.first().simplified().left(60);
    }
    if (tall)
        for (auto& e : parts) {
            // A phone frame is narrow, so type gets larger and names stay clear of the buttons below.
            e.size = std::min(1., e.size * (e.size < .1 ? 1.3 : 1.05));
            if (e.shape != "text" && e.h > 0 && e.h < .3)
                e.h *= .72;
            if (e.y > .75 && e.y < 1)
                e.y -= .08;
        }
    return scene;
}
QString templateFor(const QString& wish) {
    static const std::pair<const char*, const char*> words[] = {
        {"countdown", "count ?down|3.?2.?1"},
        {"counter", "count|percent|%|ring|number|statistic|\\bstat"},
        {"bars", "chart|graph|bars|compare|data"},
        {"quote", "quote|\\bsaid\\b|saying"},
        {"chapter", "chapter|part (?:one|two|\\d)|section|act \\d"},
        {"social", "handle|instagram|tiktok|social|follow|@\\w|youtube"},
        {"place", "location|place|where|city|coordinates|map|time ?stamp"},
        {"callout", "call ?out|label|arrow|point (?:to|at)|annotat"},
        {"news", "news|breaking|ticker|live|headline"},
        {"endcard", "end ?(?:card|screen)|subscribe|thanks|outro|credits|the end"},
        {"party", "confetti|celebrat|birthday|congrat|party|win"},
        {"neon", "neon|sign|night|club"},
        {"decoder", "glitch|decod|hack|code|sci.?fi|tech|matrix"},
        {"kinetic", "kinetic|punch|bold|energetic|loud|hype|impact"},
        {"dust", "dust|particle|light leak|atmosphere|mood|flare"},
        {"glass", "glass|frost|modern|clean plate"},
        {"name", "lower.?third|name|introduc|speaker|who is|role|job"},
    };
    for (const auto& [id, pattern] : words)
        if (QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption).match(wish).hasMatch())
            return id;
    return "title";
}
} // namespace aureon::creative
