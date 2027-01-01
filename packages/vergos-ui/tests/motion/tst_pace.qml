import QtQuick
import QtTest
import Vergos.UI as UI

// Run once twice as fast and once half as fast as VERGOS ships.
Item {
    UI.Spring {
        id: spring
        motion: ({ response: 0.30, damping: 1 })
    }
    UI.Spring {
        id: hand
        motion: ({ response: 0.14, damping: 1 })
    }

    TestCase {
        name: "Pace"

        // How far each has gone after the same time says how fast it goes:
        // a spring without swing is at 1 - (1 + wt)e^-wt.
        function expected(response: real, seconds: real): real {
            const wt = 2 * Math.PI / response * seconds;
            return 1 - (1 + wt) * Math.exp(-wt);
        }
        function reached(thing, response: real): void {
            thing.jump(0);
            const start = Date.now();
            thing.to = 1;
            tryVerify(() => thing.value > 0.3, 2000, "never got going");
            const seconds = (Date.now() - start) / 1000;
            // A frame either way.
            verify(thing.value <= expected(response, seconds + 0.03) + 0.02, `${thing.value} after ${seconds} s is too fast`);
            verify(thing.value >= expected(response, seconds - 0.05) - 0.02, `${thing.value} after ${seconds} s is too slow`);
        }

        function test_pace() {
            const pace = UI.Style.motionPace;
            verify(Math.abs(pace - 0.5) < 0.001 || Math.abs(pace - 2) < 0.001, `pace ${pace}`);
            compare(UI.Style.motionNormal, Math.round(250 * pace));
            compare(UI.Style.settleTime({ response: 0.2 }), Math.round(186 * pace));
            reached(spring, 0.30 * pace);
            // What follows a finger never lags behind it.
            reached(hand, 0.14 * Math.min(1, pace));
        }
    }
}
