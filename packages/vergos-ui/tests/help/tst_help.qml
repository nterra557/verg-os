// The question asked of the search service, Show me and F1's page, against
// the stand-in service beside this folder. Run through ctest (help).
import QtQuick
import QtQuick.Templates as T
import QtTest
import Vergos.UI as UI

Item {
    id: root
    width: 900
    height: 600

    UI.Answers {
        id: answers
    }
    SignalSpy {
        id: answered
        target: answers
        signalName: "answered"
    }

    Flickable {
        id: page
        x: 100
        y: 60
        width: 700
        height: 480
        contentHeight: 2000

        UI.Toggle {
            id: near
            x: 600
            y: 100
        }
        UI.Button {
            id: far
            x: 20
            y: 1500
            text: "Far away"
        }
    }

    UI.ShowMe {
        id: showMe
        anchors.fill: parent
        targets: ({ "far": () => far, "never": () => null })
    }

    TestCase {
        name: "answers"
        when: windowShown

        function init() {
            answers.question = "";
            answered.clear();
        }

        function test_answer() {
            answers.missing = ["windowsapp"];
            answers.question = "  Sure   thing ";
            verify(answers.waiting);
            tryCompare(answers, "waiting", false);
            compare(answers.level, "sure");
            compare(answers.results.length, 2);
            compare(answers.results[0].title, "Night light");
        }

        // The slow answer to the first words comes after the quick one to
        // the next, and changes nothing.
        function test_lateAnswer() {
            answers.question = "slow one";
            wait(200);
            answers.question = "maybe thing";
            tryCompare(answers, "level", "maybe");
            wait(700);
            compare(answers.level, "maybe");
        }

        // An answer stays until the next one, so a list never flashes empty.
        function test_keepsTheLast() {
            answers.question = "sure thing";
            tryCompare(answers, "level", "sure");
            answered.clear();
            answers.question = "sure thing 2";
            compare(answers.level, "sure");
            tryCompare(answers, "level", "none");
            compare(answered.count, 1);
        }

        function test_short() {
            answers.question = "mu";
            verify(!answers.waiting);
            compare(answers.results.length, 0);
        }
    }

    TestCase {
        name: "showMe"
        when: windowShown

        function init() {
            showMe.clear();
            page.contentY = 0;
            near.checked = false;
        }

        function test_scrollsAndRings() {
            showMe.start("far-topic");
            tryCompare(showMe, "active", true);
            compare(showMe.title, "Far away");
            compare(showMe.text, "Press it.");
            tryVerify(() => page.contentY > 1000 && showMe.seen);
            tryVerify(() => Math.abs(showMe.spot.y - far.mapToItem(root, 0, 0).y) < 1);
            verify(far.mapToItem(root, 0, 0).y < 540);
        }

        function test_clickReachesTheControl() {
            showMe.show(near, "Switch", "Turn it on.");
            tryVerify(() => showMe.opacity === 1);
            mouseClick(root, 300, 200);
            verify(showMe.active);
            mouseClick(near);
            verify(near.checked);
            verify(!showMe.active);
        }

        function test_keyboard() {
            showMe.show(near, "Switch", "Turn it on.");
            tryVerify(() => showMe.opacity === 1);
            keyClick(Qt.Key_Escape);
            verify(!showMe.active);
            verify(near.activeFocus);
            verify(!near.checked);
            showMe.show(near, "Switch", "Turn it on.");
            keyClick(Qt.Key_Return);
            verify(!showMe.active);
            verify(!near.checked);
        }

        function test_cardLeavesTheControlClear() {
            for (const spot of [[20, 400], [500, 400], [500, 60], [20, 60]]) {
                near.x = spot[0];
                near.y = spot[1];
                showMe.show(near, "Switch", "Turn it on.");
                wait(50);
                const c = showMe.card;
                const s = showMe.spot;
                verify(c.x >= s.x + s.width || c.x + c.width <= s.x || c.y >= s.y + s.height || c.y + c.height <= s.y);
            }
            near.x = 600;
            near.y = 100;
        }

        function test_nothingToPointAt() {
            showMe.start("never-topic");
            showMe.start("no such topic");
            wait(300);
            verify(!showMe.active);
        }

        function test_goesWithItsControl() {
            showMe.show(near, "Switch", "Turn it on.");
            near.visible = false;
            tryCompare(showMe, "active", false);
            near.visible = true;
        }
    }
}
