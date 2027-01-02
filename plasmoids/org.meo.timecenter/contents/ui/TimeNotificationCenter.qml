import QtQuick
import MeoKDE 1.0
StatusCenterView {
    id: root

    property bool use24HourClock: true // compatibility for existing callers
    centerMode: "timeCalendarNotifications"
    clockFormat: root.use24HourClock ? "24h" : "12h"
}
