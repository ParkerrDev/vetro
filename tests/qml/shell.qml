// A throwaway Quickshell config for tests/qml.sh: it compiles the entry point of
// every Vetro plugin the way Omarchy's shell loads one, by the URL it has under
// ~/.config/omarchy/plugins (a link into this repository), and says what came
// of each. The notification model also runs without a window or daemon.
import QtQuick
import Quickshell
import "vetro.lib"

ShellRoot {
  property var entries: [
    "vetro.barglass/Glass.qml", "vetro.center/Center.qml", "vetro.center-button/Bell.qml",
    "vetro.lock/Service.qml", "vetro.lock/LockView.qml", "vetro.menu/Menu.qml", "vetro.menu/BarWidget.qml",
    "vetro.notifications/Service.qml", "vetro.osd/Osd.qml", "vetro.cards/Panels.qml",
    "vetro.workspaces/Workspaces.qml", "vetro.bar/Bar.qml", "vetro.bar/VetroPane.qml",
    "vetro.marketplace/marketplace/BarWidget.qml"
  ]

  Component.onCompleted: {
    const notes = Notifications
    notes.take({id: 1, toast: {up: true}})
    if (notes.visibleToasts("left", 5).length !== 1)
      throw Error("initial toast missing")
    notes.centerScreen = "left"
    notes.take({id: 2, toast: {up: true}})
    if (notes.all.length !== 2 || notes.visibleToasts("left", 5).length || notes.visibleToasts("right", 5).length !== 2)
      throw Error("the panel must absorb both toasts only on its own screen")
    notes.centerScreen = ""
    if (notes.visibleToasts("left", 5).length)
      throw Error("closing replayed a notification")
    notes.take({id: 2, toast: {up: true}})
    if (notes.visibleToasts("left", 5).length !== 1 || notes.all.length !== 2)
      throw Error("a replacement should show once")
    notes.receive(JSON.stringify({event: "closed", id: 2}))
    if (notes.all.length !== 1 || notes.visibleToasts("left", 5).length)
      throw Error("a dismissed notification remained visible")

    const base = "file://" + Quickshell.env("PLUGINS") + "/"
    for (const entry of entries) {
      const component = Qt.createComponent(base + entry)
      const errors = component.status === Component.Error ? component.errorString().replace(/\n/g, " | ") : ""
      console.log("COMPONENT " + entry + " status=" + component.status + " " + errors)
    }
    console.log("COMPONENTS DONE")
  }
}
