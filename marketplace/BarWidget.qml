import QtQuick
import QtQuick.Shapes
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Ui

// Optional tray control. Installing or enabling it changes no desktop settings.
BarWidget {
  id: root
  moduleName: "io.github.parkerrdev.vetro"
  readonly property string control: decodeURIComponent(String(Qt.resolvedUrl("control")).replace(/^file:\/\//, ""))
  property string mode: "setup"
  Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  Process {
    id: probe
    command: [root.control, "state"]
    stdout: StdioCollector {
      onStreamFinished: {
        const value = text.trim()
        if (["setup", "ready", "off", "repair"].indexOf(value) >= 0) root.mode = value
      }
    }
  }
  Timer {
    interval: 30000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: if (!probe.running) probe.running = true
  }
  function shellQuote(value) { return "'" + value.replace(/'/g, "'\\''") + "'" }
  function activate(button) {
    if (mode === "setup" || mode === "repair") {
      Util.execArgv(["omarchy-launch-floating-terminal-with-presentation", shellQuote(control) + " " + mode])
    } else {
      Util.execArgv([control, button === Qt.RightButton ? "toggle" : "open"])
    }
    refresh.restart()
  }
  Timer { id: refresh; interval: 1500; onTriggered: if (!probe.running) probe.running = true }
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight
  // The two round strokes of vetro-symbolic.svg, in the bar's own colours.
  Component {
    id: mark
    Shape {
      width: 16
      height: 16
      ShapePath {
        strokeColor: button.active && button.useActiveColor ? button.activeColor : button.foreground
        strokeWidth: 4.3
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        fillColor: "transparent"
        startX: 3.7
        startY: 3.9
        PathLine { x: 8; y: 12.2 }
        PathLine { x: 12.3; y: 3.9 }
      }
    }
  }
  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: root.mode === "repair" ? "!" : ""
    iconComponent: root.mode === "repair" ? null : mark
    active: root.mode === "ready"
    tooltipText: strings.t(root.mode)
    onPressed: function(button) { root.activate(button) }
  }
}
