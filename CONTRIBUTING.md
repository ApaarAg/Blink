# Contributing to Blink

Thank you for your interest in contributing to **Blink**! Whether this is your first open-source pull request or your hundredth, you are welcome here.

Blink started as a 20-20-20 eye break reminder, and our goal is to grow it into a calm, free, **offline desk-health companion** for Linux and Android (covering eye rest, breathing, hydration, posture/stretches, and wider Linux desktop support including Wayland).

---

## Where to Start

1. Browse the [open issues](https://github.com/francescaClementine/Blink/issues).
2. Look for labels that fit your experience:
   - `good first issue` — great for first-time contributors
   - `linux` — C11, GTK3, GLib, Cairo, Meson
   - `android` — Kotlin, Jetpack Compose, Gradle
   - `documentation` / `testing` — docs, device testing, screenshots
3. **Comment on the issue** saying you'd like to work on it, and wait for it to be assigned before opening a PR (so two people don't duplicate work).

---

## Winter of Code Social (WOCS) 2026

Blink is part of **Winter of Code Social (WOCS) 2026**!

- Register on the WOCS portal: https://woc.codesocial.tech
- Leaderboard: https://woc.codesocial.tech/leaderboard
- Please keep discussions public in the GitHub issues/PRs or our project forum inside the Code Social Discord (`#find-a-project`).

### Labels & Points (for WOCS Maintainers / Contributors)

Every eligible PR must have the exact lowercase labels added **before** it is merged:

| Label | Meaning | Points |
| :--- | :--- | :---: |
| `wocs` | Marks the PR as part of WOCS | — |
| `level 1` | Small or beginner-friendly fix/doc/test | 2 |
| `level 2` | Moderate feature or refactor | 5 |
| `level 3` | Large or complex feature (e.g., Wayland, new health module) | 11 |

> Labels are case- and space-sensitive (`wocs`, `level 1`, `level 2`, `level 3`). Once a PR is merged, its assigned level is final.

---

## Local Setup & Testing

### Linux (`linux/`)

**Dependencies**

```bash
# Manjaro / Arch
sudo pacman -S --needed meson ninja pkgconf gettext glib2 gtk3 \
  libayatana-appindicator libx11 libxss libcanberra

# Debian / Ubuntu
sudo apt install meson ninja-build pkg-config gettext libglib2.0-dev libgtk-3-dev \
  libayatana-appindicator3-dev libx11-dev libxss-dev libcanberra-dev \
  desktop-file-utils appstream
```

**Build & run unit tests**

```bash
meson setup linux/build linux
meson compile -C linux/build
meson test -C linux/build --print-errorlogs -v
```

**Quick live test (short intervals, doesn't modify your config)**

```bash
./linux/build/blink --work-seconds 15 --break-seconds 5 --snooze-seconds 20 \
  --idle-pause-seconds 10 --idle-reset-seconds 20
```

See [linux/WAYLAND.md](linux/WAYLAND.md) for notes on Wayland prototyping.

### Android (`android/`)

Requires **JDK 21** and **Android SDK 36**.

```bash
cd android
export JAVA_HOME=/usr/lib/jvm/java-21-openjdk
export ANDROID_HOME="$HOME/Android/Sdk"
./gradlew testDebugUnitTest assembleDebug
```

To install on a connected phone/emulator:

```bash
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

---

## Pull Request Process

1. **Fork** the repository and clone your fork.
2. **Create a branch** from `main`:
   ```bash
   git checkout -b feat/short-description
   ```
3. Make focused changes that match the scope of the issue.
4. **Run the build and unit tests** for every platform you touched (`linux/` and/or `android/`).
5. Push to your fork and **open a pull request** against `main`:
   - Link the issue (`Closes #<number>`).
   - Briefly describe what changed and how you tested it.
   - Include screenshots or a short screen recording for UI changes.
6. Respond to review feedback on the PR. Keep everything on GitHub or the Discord project forum.

---

## Translating Blink

English is the default and the fallback for anything not translated yet. You don't need to translate every string to open a PR.

### Linux (gettext)

You need the `gettext` package in addition to the build dependencies above. The steps below use `de` (German); replace it with your [language code](https://www.gnu.org/software/gettext/manual/html_node/Usual-Language-Codes.html), such as `hi` or `pt_BR`.

1. Generate the template and create your translation file:
   ```bash
   meson setup linux/build linux
   meson compile -C linux/build blink-pot
   msginit --no-translator --locale=de --input=linux/po/blink.pot --output-file=linux/po/de.po
   ```
2. Add `de` on its own line in `linux/po/LINGUAS`.
3. Fill in the `msgstr` lines in `linux/po/de.po`. Keep placeholders such as `%s` and `%lld` in the same order as the English text.
4. Check the file, then install to a temporary folder and try it (your system needs the locale installed):
   ```bash
   msgfmt --check --statistics -o /dev/null linux/po/de.po
   meson setup linux/build-de linux --prefix=/tmp/blink-de
   meson install -C linux/build-de
   LC_ALL=de_DE.UTF-8 /tmp/blink-de/bin/blink
   ```

To bring existing translations up to date after strings change, run `meson compile -C linux/build blink-update-po`.

When you add visible text to `linux/src/`, wrap it in `_("...")` (or `ngettext()` for counts), and list any new source file in `linux/po/POTFILES`. `timer.c` does not use gettext, so mark its strings with `N_("...")` and translate them where they are shown.

### Android

Copy `android/app/src/main/res/values/strings.xml` to `values-<language>/strings.xml` (for example `values-de/`) and translate the text inside each element. Keep the `name` attributes and placeholders such as `%1$s` unchanged. Android picks the language from the system settings. New visible text belongs in `values/strings.xml`, not in Kotlin code.

---

## Project Rules & Conventions

- **Stay offline & private:** No network requests, analytics, tracking, or required accounts.
- **Never trap the user:** On Linux, never grab the keyboard/pointer; `Esc` must always dismiss breaks even in strict mode. On Android, `×` / Back must always dismiss.
- **Keep it lightweight:** Avoid heavy new dependencies. Pure timer/logic modules should stay decoupled from UI so they remain unit-testable.
- **Match existing style:**
  - **Linux:** C11, GTK3/GLib conventions, clean warning-free builds, CSS in `linux/data/style.css`.
  - **Android:** Kotlin, Jetpack Compose, keep unit tests in `android/app/src/test/`.
- **Keep commits clean:** Use short, descriptive commit messages (e.g., `feat: ...`, `fix: ...`, `docs: ...`).

---

## AI Usage Policy

AI-assisted contributions are **allowed with disclosure**, as long as:

1. You **understand and review** every line you submit and can explain it during PR review.
2. You **build, test, and verify** the changes yourself before opening a PR.
3. You briefly mention in the PR description if AI tools helped generate part of the code.

Blindly pasted, untested, or unreviewed AI-generated PRs will be closed.

---

## Need Help?

- Ask on the relevant GitHub issue or PR.
- For WOCS participants, use our project forum in the Code Social Discord `#find-a-project` channel (or `#wocs-help` for program questions).
