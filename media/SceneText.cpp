#include "SceneText.hpp"
#include <QFontDatabase>
#include <QRawFont>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <algorithm>
#include <map>

namespace aureon::media {
namespace {
QStringList familiesFor(const QString& style) {
    static const std::map<QString, QStringList> styles{
        {"sans", {"SF Pro Display", "Inter", "Helvetica Neue", "Segoe UI", "Arial"}},
        {"display", {"Avenir Next", "Montserrat", "Futura", "Segoe UI Black", "Arial Black", "Arial"}},
        {"condensed", {"Avenir Next Condensed", "DIN Condensed", "Oswald", "Bahnschrift", "Arial Narrow", "Arial"}},
        {"serif", {"New York", "Georgia", "Cambria", "Times New Roman"}},
        {"elegant", {"Didot", "Bodoni 72", "Playfair Display", "Garamond", "Georgia"}},
        {"mono", {"SF Mono", "Menlo", "Cascadia Mono", "Consolas", "Courier New"}},
        {"hand", {"Bradley Hand", "Noteworthy", "Segoe Script", "Comic Sans MS"}},
        {"round", {"SF Pro Rounded", "Arial Rounded MT Bold", "Nunito", "Verdana"}}};
    const auto it = styles.find(style);
    auto wanted = it == styles.end() ? QStringList{style} + styles.at("sans") : it->second;
    wanted.removeIf([](const QString& family) { return !QFontDatabase::hasFamily(family); });
    return wanted;
}
QFont fontFor(const Element& e, double pixels) {
    thread_local std::map<QString, QStringList> known;
    auto it = known.find(e.font);
    if (it == known.end())
        it = known.emplace(e.font, familiesFor(e.font)).first;
    QFont font;
    if (!it->second.isEmpty())
        font.setFamilies(it->second);
    font.setPixelSize(std::max(1, qRound(pixels)));
    font.setWeight(QFont::Weight(e.weight));
    font.setItalic(e.italic);
    if (e.tracking != 0)
        font.setLetterSpacing(QFont::AbsoluteSpacing, e.tracking * pixels);
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}
struct Lines {
    double width = 0, height = 0;
    bool fits = true;
};
Lines breakLines(QTextLayout& layout, const Element& e, double pixels, double limit) {
    Lines result;
    const double step = pixels * e.leading;
    layout.beginLayout();
    for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(limit);
        line.setPosition({0, result.height});
        // Letter spacing after the last letter would push the line off center.
        const double wide = line.naturalTextWidth() - e.tracking * pixels;
        result.fits &= wide <= limit * 1.001;
        result.width = std::max(result.width, wide);
        result.height += step;
    }
    layout.endLayout();
    return result;
}
Glyphs outline(const QTextLayout& layout, const QTextLine& line, int from, int count, QPointF shift,
               double step) {
    Glyphs result;
    for (const auto& run : layout.glyphRuns(from, count)) {
        const auto raw = run.rawFont();
        const auto glyphs = run.glyphIndexes();
        const auto places = run.positions();
        bool drawn = false;
        for (qsizetype i = 0; i < glyphs.size(); ++i) {
            const auto path = raw.pathForGlyph(glyphs[i]);
            drawn |= path.isEmpty();
            result.path.addPath(path.translated(places[i] + shift));
        }
        if (drawn && result.path.isEmpty()) {
            auto moved = run;
            auto at = places;
            for (auto& p : at)
                p += shift;
            moved.setPositions(at);
            result.drawn << moved;
        }
    }
    const double left = line.cursorToX(from), right = line.cursorToX(from + count);
    result.cell = {left + shift.x(), line.y() + shift.y(), right - left, step};
    return result;
}
Typeset arrange(const Element& e, const QString& written, QSizeF canvas) {
    Typeset result;
    auto text = (e.caps ? written.toUpper() : written).trimmed();
    text.replace('\n', QChar::LineSeparator);
    if (text.isEmpty())
        return result;
    const double limit = e.w > 0 ? e.w * canvas.width() : canvas.width() * .92;
    const double tall = e.h > 0 ? e.h * canvas.height() : canvas.height() * .95;
    double pixels = std::max(4., e.size * std::min(canvas.width(), canvas.height()));
    QTextLayout layout;
    layout.setText(text);
    QTextOption wrap;
    wrap.setWrapMode(QTextOption::WordWrap);
    layout.setTextOption(wrap);
    Lines lines;
    for (;;) {
        layout.setFont(fontFor(e, pixels));
        lines = breakLines(layout, e, pixels, limit);
        if ((lines.fits && lines.height <= tall) || pixels <= 4)
            break;
        pixels *= .94;
    }
    const double step = pixels * e.leading;
    int word = -1;
    bool gap = true;
    for (int i = 0; i < layout.lineCount(); ++i) {
        const auto line = layout.lineAt(i);
        const double wide = line.naturalTextWidth() - e.tracking * pixels;
        // Middle of the letters in the middle of their line, whatever the line height.
        const double centered = (step - line.ascent() - line.descent()) / 2;
        const QPointF shift(e.align == "left"    ? 0
                            : e.align == "right" ? -wide
                                                 : -wide / 2,
                            centered - lines.height / 2);
        QTextBoundaryFinder cluster(QTextBoundaryFinder::Grapheme, text);
        cluster.setPosition(line.textStart());
        gap = true;
        const int end = line.textStart() + line.textLength();
        for (int from = line.textStart(); from < end;) {
            int next = int(cluster.toNextBoundary());
            if (next <= from || next > end)
                next = end;
            if (text[from].isSpace())
                gap = true;
            else {
                word += std::exchange(gap, false);
                auto piece = outline(layout, line, from, next - from, shift, step);
                piece.cell.moveTop(piece.cell.top() - centered);
                piece.line = i;
                piece.word = word;
                result.letters << piece;
            }
            from = next;
        }
    }
    const double left = e.align == "left" ? 0 : e.align == "right" ? -lines.width : -lines.width / 2;
    result.bounds = {left, -lines.height / 2, lines.width, lines.height};
    result.pixels = pixels;
    return result;
}
QString drawnBy(const QString& by) {
    return by == "letter" || by == "word" || by == "line" ? by : "all";
}
} // namespace
Typeset typeset(const Element& e, const QString& text, QSizeF canvas) {
    thread_local std::map<QString, Typeset> known;
    const auto key = QStringList{text,
                                 e.font,
                                 e.align,
                                 QString::number(e.weight),
                                 QString::number(e.size),
                                 QString::number(e.tracking),
                                 QString::number(e.leading),
                                 QString::number(e.w),
                                 QString::number(e.h),
                                 QString::number(e.caps * 2 + e.italic),
                                 QString::number(canvas.width()),
                                 QString::number(canvas.height())}
                         .join(QChar(1));
    if (const auto it = known.find(key); it != known.end())
        return it->second;
    if (known.size() >= 160)
        known.clear();
    return known.emplace(key, arrange(e, text, canvas)).first->second;
}
QList<Glyphs> pieces(const Typeset& type, const QString& by) {
    const auto unit = drawnBy(by);
    if (unit == "letter")
        return type.letters;
    QList<Glyphs> result;
    for (const auto& letter : type.letters) {
        const bool same = !result.isEmpty() && (unit == "all" || (unit == "line" ? result.last().line == letter.line
                                                                                 : result.last().word == letter.word));
        if (!same) {
            result << letter;
            continue;
        }
        auto& piece = result.last();
        piece.path.addPath(letter.path);
        piece.drawn << letter.drawn;
        piece.cell |= letter.cell;
    }
    return result;
}
int pieceCount(const QString& text, const QString& by) {
    const auto unit = drawnBy(by);
    if (unit == "all")
        return 1;
    if (unit == "line")
        return int(text.trimmed().count('\n')) + 1;
    if (unit == "word")
        return std::max(1, int(text.simplified().split(' ', Qt::SkipEmptyParts).size()));
    return std::max(1, int(text.simplified().remove(' ').size()));
}
} // namespace aureon::media
