pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io

// OpenAir is optional. Resolve off the volume key's path and keep a short cache.
Item {
  id: root
  property string sinkName: ""
  property string product: ""
  property string image: ""
  property var cells: []
  property double updated: 0
  property string requestedSink: ""

  onSinkNameChanged: {
    product = "";
    image = "";
    cells = [];
    updated = 0;
    refresh();
  }
  function refresh() {
    if (sinkName && Date.now() - updated > 15000 && !reader.running)
      debounce.restart();
  }
  function accept(text) {
    if (requestedSink !== sinkName || text.length > 16384) return;
    try {
      const data = JSON.parse(text);
      if (data.sink !== sinkName) return;
      const known = ["airpods-3", "sony-wh1000xm4", "ion-pathfinder-320", "yeti", "rog-strix-g16-2024"];
      if (!known.includes(data.product) || typeof data.image !== "string"
          || !data.image.startsWith("/") || !data.image.endsWith(".png")) return;
      product = data.product;
      image = "file://" + data.image;
      cells = Array.isArray(data.cells) ? data.cells.slice(0, 4).filter(c =>
        ["left", "right", "case", "buds"].includes(c.component)
        && Number.isInteger(c.percent) && c.percent >= 0 && c.percent <= 100
        && c.connected !== false) : [];
      updated = Date.now();
    } catch (error) { /* An unavailable adapter leaves the normal volume control. */ }
  }
  Timer {
    id: debounce
    interval: 80
    onTriggered: {
      root.requestedSink = root.sinkName;
      reader.running = true;
    }
  }
  Process {
    id: reader
    command: [Quickshell.env("HOME") + "/.local/bin/openair-audio-accessory"]
    stdout: StdioCollector { onStreamFinished: root.accept(this.text) }
    onExited: {
      if (root.requestedSink !== root.sinkName) root.refresh();
    }
  }
}
