import QtQuick 2.0
import Sailfish.Silica 1.0
import "pages"

ApplicationWindow {
    initialPage: Component { Funktion24TestSide {} }

    Connections {
        target: acp
        onAgentError: console.warn("agentfejl: " + error)
    }
}
