# Frost Pointer

<div dir="rtl">

مؤشر ماوس أسود بحافة بيضاء لويندوز 11، مع تأثير حركة، وشاشة تنخفض مكان الضغط، وقائمة دائرية من الزجاج السائل. منطقه ورسم المؤشر مكتوب بلغة [Blood](https://github.com/anomalyco/blood)، وطبقة ويندوز بلغة C++‎.

**التشغيل:** نزّل `frost-pointer.exe` من [Releases](https://github.com/PanDuroDev/frost-pointer/releases/latest) وشغّله. ما يحتاج تثبيت. إذا عندك إضافة Frost Dark Pointer في Windhawk، أوقفها أول.

**القائمة الدائرية:** اضغط Ctrl مع كلك يسار فوق أي برنامج:

- تصوير النافذة أو جزء من الشاشة
- نسخ نص من الشاشة، والتقاط لون
- نافذة مصغّرة عائمة
- تثبيت فوق الكل، تصغير، إغلاق (استمر بالضغط للإغلاق الإجباري)
- كتم الصوت، وتشغيل الفيديو أو إيقافه
- مواقعك، في المتصفح وعلى سطح المكتب
- عجلة الماوس تغيّر صوت البرنامج

**الإعدادات:** كلك يسار على أيقونته جنب الساعة يفتح نافذة الإعدادات. كلك يمين فيه خيار الإغلاق.

**الأدوات:** من صفحة «الأدوات» في الإعدادات تعطي أي أداة اختصاراً: Ctrl + Alt مع حرف أو رقم، أو زر الماوس الجانبي. تشتغل على النافذة تحت المؤشر، ومعها ثلاث أوامر ما لها زر في القائمة: النافذة لنصف الشاشة الأيسر أو الأيمن أو لوسطها. ومنها تفعّل تعديل الصورة قبل حفظها (قص وتعتيم وإطار)، ونسخ اللون بصيغة RGB.

**التطبيقات:** توقف التأثيرات مؤقتاً، أو توقف التأثيرات أو الاختصارات داخل تطبيق معيّن.

**التحديث:** من صفحة «عام». البرنامج ينزّل النسخة الجديدة من Releases ويتأكد من بصمتها، وإذا ما اشتغلت يرجع للقديمة. التحديث التلقائي مطفي إلا إذا شغّلته.

البرامج اللي تجيب مؤشراتها الخاصة معها تبقى على مؤشراتها.

</div>

A black mouse pointer with a white edge for Windows 11, with motion blur, a screen that sinks in where it is pressed, and a ring menu of liquid glass. Its logic and the drawing of the pointers are written in [Blood](https://github.com/anomalyco/blood), the Windows side in C++.

Ctrl + left click opens the ring: pictures of a window or an area, text and colours from the screen, a floating window, keep on top, minimise, close, mute, play, your own sites; the wheel changes the volume of the app. A click on the icon next to the clock opens the settings, a right click has the way to close it. Download it from [Releases](https://github.com/PanDuroDev/frost-pointer/releases/latest). Programs that bring pointers of their own keep those.

Open Settings from the tray icon and choose Tools. Click a shortcut, then press a letter or digit for Ctrl + Alt, or a mouse side button. Delete clears the shortcut and Esc cancels. All are off initially. Tools act under the pointer, including left half, right half and center window. The Ring page hides tools independently. Capture stays available if all applicable tools are hidden.

Turn on editing for window and screen captures to drag a selection, crop it, black it out or put a frame around it, and undo. Enter saves and copies, Esc cancels. Area capture still uses Windows Snipping Tool unless you enable Edit area captures in Frost. Drag on the pointer's monitor to select the area.

Pause effects from the tray until you resume or restart. Under Apps, every open app has switches for the effects and for the shortcuts and the ring. Exceptions are saved by executable path. RGB copying is optional.

- `frost/` – drawing, motion, blur and the pointer logic, with tests. Plain Blood, no access to anything outside.
- `app/main.blood` – the program. `host.cpp` is what it asks Windows for; every other tool has a file of its own.
- `shots/` – draws the pointers and the blur into picture files.
- `tests/live.ps1` – runs the program on GitHub's computer with a real mouse. `tests/tools.cpp` uses every tool of the ring there.

Settings and sites are kept in `%LOCALAPPDATA%\FrostPointer`. Text is recognised on the computer itself; nothing is sent. Adding a site fetches its small picture from that site, and looking for updates asks GitHub for the newest release, only when you press the button or have turned on updates at startup. A new version is only used if its SHA-256 is the one GitHub names, and the old one comes back if it does not start.

Nothing has to be installed to work on it: GitHub builds and tests every push. Blood is pre-alpha, so its version is pinned in `workspace.blood`.

The glass looks and moves like [Liquid Glass UI](https://liquidglass.onemorethink.dev/docs), ported from its source (MIT): see [THIRD-PARTY.md](THIRD-PARTY.md).

The idea of the motion blur comes from Pointer Afterimage Motion Blur by sidlikesgrapess (Unlicense).
