import QtQuick

// A modal Quick dialog only blocks its own window. A detached timeline can
// still select another clip without changing the sequence revision.
Sheet {
    required property var shell
    property var original: null
    readonly property bool current: !!original && original.clip === Studio.selectedId
                                    && original.version === Studio.revision && original.cut === Studio.sequenceId
                                    && original.project === Studio.folder.toString()
    readonly property bool canApply: current && Studio.canTrim && !Studio.busy
    function openForClip() {
        if (!Studio.canTrim || !Studio.selectedId)
            return;
        original = { clip: Studio.selectedId, version: Studio.revision, cut: Studio.sequenceId,
                     project: Studio.folder.toString() };
        if (!shell.active) {
            shell.raise();
            shell.requestActivate();
        }
        open();
    }
    onCurrentChanged: {
        if (visible && !current) {
            close();
            shell.tell("The clip or timeline changed. Reopen " + title + " to review the new selection.");
        }
    }
}
