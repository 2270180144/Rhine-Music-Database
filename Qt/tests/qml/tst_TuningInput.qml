import QtQuick
import QtTest
import "../../qml"

Item {
    id: surface
    width: 500
    height: 320
    property bool compactLayout: false
    property real stageScale: 0.5
    property bool ios: false
    function focusInputLayer() {}

    QtObject {
        id: panel
        property var state: ({modal: "settings", lyricsMode: false, commentsMode: false, settingsScrollRect: surface.compactLayout
                ? {x: 0, y: 0, width: 1000, height: 640} : null})
        property var hits: []
        property string value: ""
        property real distance: 0
        function stopSettingsFlick() { return false; }
        function dragSettings(delta) { distance += delta; }
        function wheelInput(x, y, delta, angle) { distance -= delta; }
        function action(route) {
            value = route;
            hits = hits.slice();
        }
    }
    MouseArea {
        anchors.fill: parent
        onClicked: panel.value = "button"
    }
    TouchInput { stage: surface; backend: panel }

    TestCase {
        name: "TuningInput"
        when: windowShown
        function init() {
            surface.compactLayout = false;
            panel.value = "";
            panel.distance = 0;
            panel.hits = [{x: 100, y: 100, width: 600, height: 80, tuningTrack: true,
                           minimum: -20, maximum: 20, step: 2, action: "setting:dsp-band-32:0"}];
        }
        function test_mouse() {
            mousePress(surface, 200, 70);
            mouseMove(surface, 320, 72);
            compare(panel.value, "setting:dsp-band-32:16");
            mouseMove(surface, 25, 200);
            compare(panel.value, "setting:dsp-band-32:-20");
            mouseRelease(surface, 420, 200);
            compare(panel.value, "setting:dsp-band-32:20");
            compare(panel.distance, 0);
        }
        function test_touch() {
            surface.compactLayout = true;
            const sequence = touchEvent(surface);
            sequence.press(0, surface, 200, 70).commit();
            sequence.move(0, surface, 125, 72).commit();
            tryCompare(panel, "value", "setting:dsp-band-32:-10");
            sequence.release(0, surface, 125, 72).commit();
        }
        function test_passthrough() {
            mouseClick(surface, 40, 30);
            compare(panel.value, "button");
        }
        function test_resize() {
            mousePress(surface, 200, 70);
            surface.width = 450;
            mouseRelease(surface, 320, 70);
            surface.width = 500;
            compare(panel.value, "");
        }
        function test_scroll() {
            surface.compactLayout = true;
            mouseDrag(surface, 200, 70, 1, 80);
            compare(panel.value, "");
            verify(panel.distance < 0);
        }
    }
}
