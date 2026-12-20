// Media part of media-check.sh: drives the real radio, player, audioRoute and wheelKeys objects against the emulator's
// fake radio core, media service and AudioManager (and a FIFO for the wheel keys, written by media-check.sh), and logs
// what they show ("probe: ..." lines, checked by the script). Times in ms from the start.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property var rows: []
    function at(ms, f) { var t = Qt.createQmlObject('import QtQuick 2.5; Timer {}', root); t.interval = ms; t.triggered.connect(f); t.start() }
    function stored() { var n = 0; for (var i = 0; i < radio.presets.length; i++) n += radio.presets[i].empty ? 0 : 1; return n }
    Item { id: root }
    Component.onCompleted: {
        at(500, function() { audioRoute.start(); radio.start(); player.start(); wheelKeys.start() })
        at(2000, function() {
            console.log("probe: radio " + radio.name + " band " + radio.band + " presets " + stored() + " stations " + radio.stations.length
                        + " route " + audioRoute.source + " favourite " + radio.favourite + " logo " + (radio.logo !== "") + " signal " + radio.signal)
            audioRoute.pause()
        })
        at(2600, function() { console.log("probe: radio paused " + audioRoute.paused); audioRoute.resume(); radio.recall(0) })
        at(3000, function() { console.log("probe: recalled " + radio.name) })
        // media-check.sh: wheel seek up (short) at about 4.5 s -> next favourite
        at(5400, function() { console.log("probe: wheel next favourite " + radio.name); radio.setBand("FM") })
        at(6400, function() { console.log("probe: band " + radio.band + " station " + radio.name + " list " + radio.stations.length); radio.seek(1) })
        at(7900, function() { console.log("probe: seek " + radio.name + " seeking " + radio.seeking); radio.setBand("DAB") })
        at(8900, function() { radio.tune(0x24); radio.seek(-1) })          // 538, then DAB seek down (mode 3)
        at(10400, function() { console.log("probe: seek down " + radio.name); radio.updateList() })
        at(11700, function() { console.log("probe: updating " + radio.updating + " found " + radio.updateCount) })
        at(14900, function() { console.log("probe: search ended " + !radio.updating + " list " + radio.stations.length); radio.store(7, 0x40) })  // NPO Radio 1, not a favourite yet
        at(15900, function() { console.log("probe: stored " + (radio.presets[7].name === "NPO Radio 1")); console.log("probe: removed " + radio.removeFavourite(0x40)) })
        at(16400, function() { console.log("probe: removed empty " + radio.presets[7].empty); player.select("usb") })
        at(17900, function() {
            console.log("probe: route " + audioRoute.source + " device " + player.device + " playing " + player.playing + " title " + player.title + " cover " + (player.cover !== ""))
            player.next()
        })
        at(18400, function() { player.pause() })
        at(18900, function() {
            console.log("probe: next " + player.title + " paused " + !player.playing + " " + audioRoute.paused)
            player.play()
            rows = player.browse("artists")
            console.log("probe: artists " + rows.length + " " + rows[0].title)
            rows = player.browse("album", "Viva la Vida")
            console.log("probe: album " + rows.length + " " + rows[0].title + " " + rows[0].duration)
            console.log("probe: folders " + player.browse("folders").length + " songs " + player.browse("songs").length
                        + " in folder " + player.browse("folder", player.browse("folders")[0].key).length)
            player.playTrack(rows[0].trackId)
            player.toggleShuffle()
            player.cycleRepeat()
        })
        at(19900, function() { console.log("probe: picked " + player.title + " playing " + player.playing); console.log("probe: shuffle " + player.shuffle + " repeat " + player.repeat) })
        // media-check.sh: wheel seek down (short) at about 21 s -> previous track
        at(22000, function() { console.log("probe: wheel previous " + player.title); audioRoute.select(1) })
        at(23500, function() { console.log("probe: back route " + audioRoute.source + " playing " + player.playing); Qt.quit() })
    }
}
