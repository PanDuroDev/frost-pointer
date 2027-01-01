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

البرامج اللي تجيب مؤشراتها الخاصة معها تبقى على مؤشراتها.

</div>

A black mouse pointer with a white edge for Windows 11, with motion blur, a screen that sinks in where it is pressed, and a ring menu of liquid glass. Its logic and the drawing of the pointers are written in [Blood](https://github.com/anomalyco/blood), the Windows side in C++.

Ctrl + left click opens the ring: pictures of a window or an area, text and colours from the screen, a floating window, keep on top, minimise, close, mute, play, your own sites; the wheel changes the volume of the app. A click on the icon next to the clock opens the settings, a right click has the way to close it. Download it from [Releases](https://github.com/PanDuroDev/frost-pointer/releases/latest). Programs that bring pointers of their own keep those.

- `frost/` – drawing, motion, blur and the pointer logic, with tests. Plain Blood, no access to anything outside.
- `app/main.blood` – the program. `host.cpp` is what it asks Windows for; every other tool has a file of its own.
- `shots/` – draws the pointers and the blur into picture files.
- `tests/live.ps1` – runs the program on GitHub's computer with a real mouse. `tests/tools.cpp` uses every tool of the ring there.

Settings and sites are kept in `%LOCALAPPDATA%\FrostPointer`. Text is recognised on the computer itself; nothing is sent. Only adding a site fetches its small picture, from that site.

Nothing has to be installed to work on it: GitHub builds and tests every push. Blood is pre-alpha, so its version is pinned in `workspace.blood`.

The idea of the motion blur comes from Pointer Afterimage Motion Blur by sidlikesgrapess (Unlicense).
