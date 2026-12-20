// Sound part of sound-check.sh: SoundSettings (`sound`) against the emulator's AudioManager. Reads the radio's
// values, moves a band (the ambiance goes to User first), loudness, all sources, a preset saved and loaded,
// balance / fader / distribution on sink 1, speed volume.
import QtQuick 2.5
import QtQuick.Window 2.2

Window {
    width: 10; height: 10
    property int step: 0
    function line(s) { console.log("probe: " + s) }
    Timer {
        interval: 400; repeat: true; running: true
        onTriggered: {
            switch (step++) {
            case 0: sound.refresh(); break
            case 1: line("source " + sound.source + " bass " + sound.bass + " loudness " + sound.loudness + " ambiance " + sound.ambiance)
                    sound.setSource(16, 2); break
            case 2: line("ambiance " + sound.ambiance); sound.setSource(13, 3); break
            case 3: line("bass " + sound.bass + " ambiance " + sound.ambiance); sound.setSource(20, 0); break
            case 4: line("loudness " + sound.loudness); sound.savePreset(1); break
            case 5: line("active preset " + sound.activePreset); sound.setSource(13, -4); break
            case 6: line("after move preset " + sound.activePreset); sound.loadPreset(1); break
            case 7: line("loaded bass " + sound.bass + " preset " + sound.activePreset); sound.setAllSources(true); sound.setSource(15, 5); break
            case 8: line("all " + sound.allSources + " treble " + sound.treble); sound.setAllSources(false)
                    sound.setSink(11, -3); sound.setSink(12, 2); sound.setSink(17, 2); sound.setSystem(33, 2); break
            case 9: line("balance " + sound.balance + " fader " + sound.fader + " distribution " + sound.distribution + " speed " + sound.speedVolume); Qt.quit()
            }
        }
    }
}
