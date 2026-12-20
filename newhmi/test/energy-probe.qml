// Part of energy-check.sh: logs the Energy screen's data (`energy`, src/car/Energy) whenever it changes.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property string last: ""
    Timer {
        interval: 100; repeat: true; running: true
        onTriggered: {
            var t = energy.trip
            var s = t.km === undefined ? "no trip" : "trip " + t.km.toFixed(1) + " km " + t.kwh.toFixed(2) + " kWh soc " + t.socStart + ">" + t.soc
                    + " range " + t.rangeStart + ">" + t.range + " trend " + energy.rangeTrend.length + " trips " + energy.trips.length
            if (s !== last)
                console.log("probe: " + (last = s))
        }
    }
}
