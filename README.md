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

افتح الإعدادات من أيقونة الساعة ثم «الأدوات». اضغط زر الاختصار بجانب الأداة ثم حرفًا إنجليزيًا أو رقمًا لإضافته إلى Ctrl + Alt، أو اضغط أحد زرّي الماوس الجانبيين. اضغط Delete لإزالة الاختصار أو Esc للتراجع. الاختصارات متوقفة في البداية وتعمل على النافذة تحت المؤشر. منها تقدر توسّط النافذة أو تنقلها لنصف الشاشة. من «القائمة الدائرية» تقدر تخفي أدوات بدون تعطيل اختصاراتها. لو أخفيت كل الأدوات المتاحة يبقى التصوير.

فعّل تحرير لقطة النافذة أو الشاشة لو تبي تقص الصورة أو تعتّم جزءًا منها. اسحب للتحديد ثم اختر الأمر. Enter للحفظ والنسخ وEsc للإلغاء. تصوير المنطقة يفتح أداة ويندوز كالعادة، إلا إذا فعّلت «تحرير لقطة المنطقة». وقتها اسحب على الشاشة اللي عليها المؤشر لتحديد الجزء المطلوب.

من قائمة الأيقونة تقدر توقف التأثيرات مؤقتًا وتعيدها بنفس الخيار. في «التطبيقات» اختر برنامجًا مفتوحًا لتعطيل التأثيرات أو الاختصارات والقائمة أو كليهما أثناء نشاطه. تُحفظ الاستثناءات حسب مسار البرنامج. تقدر أيضًا تختار نسخ اللون بصيغة RGB بدل HEX.

البرامج اللي تجيب مؤشراتها الخاصة معها تبقى على مؤشراتها.

</div>

A black mouse pointer with a white edge for Windows 11, with motion blur, a screen that sinks in where it is pressed, and a ring menu of liquid glass. Its logic and the drawing of the pointers are written in [Blood](https://github.com/anomalyco/blood), the Windows side in C++.

Ctrl + left click opens the ring: pictures of a window or an area, text and colours from the screen, a floating window, keep on top, minimise, close, mute, play, your own sites; the wheel changes the volume of the app. A click on the icon next to the clock opens the settings, a right click has the way to close it. Download it from [Releases](https://github.com/PanDuroDev/frost-pointer/releases/latest). Programs that bring pointers of their own keep those.

Open Settings from the tray icon and choose Tools. Click a shortcut, then press a letter or digit for Ctrl + Alt, or a mouse side button. Delete clears the shortcut and Esc cancels. All are off initially. Tools act under the pointer, including left half, right half and center window. The Ring page hides tools independently. Capture stays available if all applicable tools are hidden.

Turn on editing for window and screen captures to drag a selection, crop or black it out, and undo the last edit. Enter saves and copies, Esc cancels. Area capture still uses Windows Snipping Tool unless you enable Edit area captures in Frost. Drag on the pointer's monitor to select the area.

Pause effects from the tray until you resume or restart. Under Apps, choose a running app to turn off effects, shortcuts and the ring, or both while it is in the foreground. Exceptions are saved by executable path. RGB copying is optional.

- `frost/` – drawing, motion, blur and the pointer logic, with tests. Plain Blood, no access to anything outside.
- `app/main.blood` – the program. `host.cpp` is what it asks Windows for; every other tool has a file of its own.
- `shots/` – draws the pointers and the blur into picture files.
- `tests/live.ps1` – runs the program on GitHub's computer with a real mouse. `tests/tools.cpp` uses every tool of the ring there.

Settings and sites are kept in `%LOCALAPPDATA%\FrostPointer`. Text is recognised on the computer itself; nothing is sent. Only adding a site fetches its small picture, from that site.

Nothing has to be installed to work on it: GitHub builds and tests every push. Blood is pre-alpha, so its version is pinned in `workspace.blood`.

The idea of the motion blur comes from Pointer Afterimage Motion Blur by sidlikesgrapess (Unlicense).
