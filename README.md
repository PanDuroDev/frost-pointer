# Frost Pointer

<div dir="rtl">

مؤشر ماوس أسود بحافة بيضاء مع تأثير حركة، مكتوب بلغة [Blood](https://github.com/anomalyco/blood). هذي **تجربة**: فيها أشكال المؤشر وتأثير الحركة وتأثير الضغط فقط.

**التشغيل:** افتح آخر تشغيل ناجح في صفحة Actions، ونزّل `frost-pointer`، وشغّل الملف. ما يحتاج تثبيت. للإغلاق اضغط أيقونته جنب الساعة.

إذا عندك إضافة Frost Dark Pointer في Windhawk، أوقفها أول.

</div>

A black mouse pointer with a white edge and motion blur, written in [Blood](https://github.com/anomalyco/blood). This is a trial: the pointer shapes, the motion blur and the press effect only.

- `frost/` – drawing, motion, blur and the pointer logic, with tests. Plain Blood, no access to anything outside.
- `app/` – the program. `host.c` is the thin layer to Windows.
- `shots/` – draws the pointers and the blur into picture files.
- `tests/live.ps1` – runs the program on GitHub's computer with a real mouse.

Nothing has to be installed to work on it: GitHub builds and tests every push. Blood is pre-alpha, so its version is pinned in `workspace.blood`.

The idea of the motion blur comes from Pointer Afterimage Motion Blur by sidlikesgrapess (Unlicense).
