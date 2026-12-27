#include "Artwork.hpp"
#include "Book.hpp"
#include "Example.hpp"
#include <QDir>

namespace aureon::creative {
Book exampleBook(const QString& folder, const ProjectView& view, const QString& resources) {
    Book book;
    book.script("Before the rain comes, Noah carries a wooden hammer across the unfinished ark. The "
                "wind rises. One final strike sets the nail.");
    auto reference = [&](QString type, QString title, QString notes, QStringList views) {
        auto id = book.addAsset(type, title, notes);
        for (const auto& name : views) {
            auto digest = storeReference(folder, study(type, name, title, 1));
            book.approve(book.offer(id, name, digest, "Sample"));
        }
    };
    reference("Character", "Noah", "Weathered face, gray beard and a dark linen robe.",
              viewsFor("Character"));
    reference("Set", "Ark Deck", "Timber deck with low rails and the sea beyond.", {"Wide"});
    reference("Prop", "Hammer", "Wooden mallet with an iron band.", {"Main"});
    reference("Style", "Dusk", "Warm amber sky, deep blue shadows.", {"Look"});
    auto card = [&](const Id& clip, QString prompt, int seconds) {
        const auto& c = view.sequence.get(clip);
        const auto& file = view.library.at(c.source.id);
        auto name = QString::fromStdString(c.label);
        const auto id = book.saveShot({}, name, prompt, seconds);
        Take t;
        t.id = QString::fromStdString(c.source.id);
        t.operation = fresh();
        t.shot = id;
        t.revision = 1;
        t.route = "local.motion";
        t.sample = true;
        t.digest = QString::fromStdString(file.digest);
        t.suffix = "mov";
        t.label = name;
        t.prompt = prompt;
        t.poster = storeReference(folder, loadPicture(QDir(resources).filePath(name + ".jpg")));
        t.frames = c.source.frames;
        t.references = book.shot(id).current().references;
        book.attach(t);
        book.choose(id, t.id);
    };
    card("wide", "Reveal @ArkDeck at @Dusk as @Noah approaches.", 4);
    card("follow", "Follow @Noah across @ArkDeck with the @Hammer in his right hand.", 5);
    card("strike", "Move in close as the @Hammer hits the nail.", 3);
    return book;
}
} // namespace aureon::creative
