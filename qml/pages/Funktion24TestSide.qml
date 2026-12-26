import QtQuick 2.0
import Sailfish.Silica 1.0

Page {
    SilicaFlickable {
        anchors.fill: parent
        contentHeight: kolonne.height

        Column {
            id: kolonne
            width: parent.width
            spacing: Theme.paddingLarge

            PageHeader {
                title: "Funktion 24 selvtest"
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                wrapMode: Text.Wrap
                text: "Syntetisk skærmbillede uden private data"
                color: Theme.primaryColor
            }

            Rectangle {
                width: parent.width - 2 * Theme.horizontalPageMargin
                height: 240
                x: Theme.horizontalPageMargin
                radius: 8
                color: "#2e7d32"

                Label {
                    anchors.centerIn: parent
                    text: "FUNKTION 24"
                    color: "#ffffff"
                    font.pixelSize: 32
                    font.bold: true
                }
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * Theme.horizontalPageMargin
                wrapMode: Text.Wrap
                text: "Grøn firkant med hvid tekst"
                color: Theme.secondaryColor
            }
        }
    }
}
