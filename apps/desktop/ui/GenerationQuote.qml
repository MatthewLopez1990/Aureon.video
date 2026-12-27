pragma ComponentBehavior: Bound
import QtQuick

QtObject {
    id: price
    required property string modelId
    required property int count
    property int seconds: 0
    property bool sound: false
    property var info: ({})
    readonly property bool manual: !!info.manual
    readonly property string issue: info.issue || ""
    readonly property bool videoBusy: !info.image && Film.videoWorking && Film.videoSlotBusy(modelId)
    readonly property bool ready: count > 0 && !!info.price && !issue && !Studio.busy && !Studio.readOnly && !videoBusy
    readonly property string label: {
        if (manual)
            return "Choose an image in your app, then import it.";
        if (!info.price)
            return issue;
        const source = info.remote ? info.provider + (info.account ? " · " + info.account : "") : "On this device";
        const cost = info.price.startsWith("$") ? "Est. " + info.price : info.price;
        return source + "  ·  " + cost + (issue && !info.budgetBlocked ? "  ·  " + issue : "");
    }
    property Connections updates: Connections {
        target: Film
        function onPlanningChanged() { price.refresh(); }
    }
    // The exact stored price, written the way Aureon writes every price. Micro-dollars in.
    function money(micros) {
        const cents = (micros / 1e6).toFixed(6).replace(/0{1,4}$/, "");
        return "$" + cents;
    }
    // One estimate and how it was worked out. A model priced by the second doubles with its length.
    function itemize(model, takes, length, withSound) {
        const total = Film.estimate(model, takes, takes * length, withSound);
        const cost = total.cost ?? -1;
        const one = Film.estimate(model, 1, 1, withSound).cost ?? -1;
        const timed = one > 0 && Film.estimate(model, 1, 2, withSound).cost > one;
        const parts = takes > 1 ? [takes + " takes"] : [];
        if (timed)
            parts.push(length + " s", money(one) + "/s");
        else if (takes > 1 && one > 0)
            parts.push(money(one));
        return {
            cost: cost,
            price: total.price || "Check rate",
            blocked: !!total.budgetBlocked,
            math: cost < 0 ? "No published rate" : parts.length > 1 ? parts.join(" × ") : ""
        };
    }
    // Micro-dollars left in the project limit, or -1 without a limit.
    function remaining() {
        if (Film.budget < 0)
            return -1;
        const used = text => Number(String(text).replace("$", "")) || 0;
        return Math.max(0, Math.round((Film.budget - used(Film.spending.settled) - used(Film.spending.reserved)) * 1e6));
    }
    function refresh() {
        info = Film.estimate(modelId, count, seconds, sound);
    }
    Component.onCompleted: refresh()
    onCountChanged: refresh()
    onModelIdChanged: refresh()
    onSecondsChanged: refresh()
    onSoundChanged: refresh()
}
