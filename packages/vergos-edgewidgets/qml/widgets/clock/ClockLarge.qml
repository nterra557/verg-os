pragma ComponentBehavior: Bound

import QtQuick
import Vergos.UI as UI
import org.vergos.edgewidgets

// An analogue face with the time and date beside it, over up to four other
// cities.
Column {
    id: face

    required property var owner

    spacing: 10

    Row {
        width: parent.width
        spacing: 12

        ClockFace {
            id: dial
            now: face.owner.now
            second: face.owner.second
            animate: face.owner.animate
        }

        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - dial.width - parent.spacing
            spacing: 2

            Row {
                id: reading

                // The largest size at which the time and its seconds both fit
                // beside the dial: at full size the seconds ran off the edge
                // of the card (#769). Whole pixels per digit can make the
                // smaller time up to 4 px wider than its share.
                readonly property real fullSize: face.owner.twelveHour ? 25 : 30
                readonly property real wanted: fullTime.implicitWidth + spacing + seconds.implicitWidth
                readonly property real fit: wanted > parent.width ? (parent.width - 4) / wanted : 1

                spacing: 4

                // Never seen: how wide the time is at full size.
                Item {
                    opacity: 0

                    UI.SteadyDigits {
                        id: fullTime
                        size: reading.fullSize
                        weight: UI.Style.weightLight
                        text: time.text
                        Accessible.ignored: true
                    }
                }

                UI.SteadyDigits {
                    id: time
                    size: reading.fullSize * reading.fit
                    weight: UI.Style.weightLight
                    color: EdgeInk.ink
                    text: UI.TimeFormat.withoutMarker(face.owner.now)
                }
                UI.SteadyDigits {
                    id: seconds
                    opacity: face.owner.seconds ? 1 : 0
                    anchors.baseline: time.baseline
                    size: 13
                    color: EdgeInk.faint
                    text: String(face.owner.second).padStart(2, "0")
                }
            }
            UI.Label {
                width: parent.width
                size: face.owner.subSize
                color: EdgeInk.sub
                text: EdgeLocale.date(face.owner.now, face.owner.shortDateFormat)
                    + (face.owner.twelveHour ? " " + face.owner.marker : "")
            }
        }
    }

    Column {
        visible: face.owner.cities.length > 0
        width: parent.width
        spacing: 5

        Repeater {
            model: face.owner.cities

            Item {
                id: city
                required property string modelData
                readonly property bool day: face.owner.dayIn(modelData)

                width: parent.width
                height: name.implicitHeight

                UI.Icon {
                    id: icon
                    anchors.verticalCenter: parent.verticalCenter
                    name: city.day ? "sun" : "moon"
                    size: 12
                    color: city.day ? face.owner.dayColour : face.owner.nightColour
                }
                UI.Label {
                    id: name
                    anchors.left: icon.right
                    anchors.leftMargin: 6
                    anchors.right: there.left
                    anchors.rightMargin: 8
                    size: 12.5
                    color: EdgeInk.sub
                    text: WorldClock.city(city.modelData)
                }
                UI.Label {
                    id: there
                    anchors.right: parent.right
                    size: 12.5
                    font.weight: UI.Style.weightMedium
                    font.features: { "tnum": 1 }
                    color: EdgeInk.ink
                    text: face.owner.timeIn(city.modelData)
                }
            }
        }
    }
}
