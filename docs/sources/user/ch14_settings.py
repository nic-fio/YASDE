# Manuale utente di YASDE: capitolo 14.

from build import c, code, h4, note, p, rif, shot, steps, table, tip, ui, ul, warn


S1 = p("YASDE has no settings window. What you arrange (wallpaper, icons, widgets, pinned apps, volume, folders) is saved "
       "by itself, for each phone, and comes back at the next start. A few options exist only as lines in a file you can edit by hand.", lead=True) + \
    table(["What is saved", "Where you set it"], [
        ["Wallpaper type, colors, picture and fit", rif("The wallpaper")],
        ["The theme (the look of YASDE), for the whole program", rif("Themes")],
        ["Icons and their place on the grid", rif("Icons")],
        ["Widgets: kind, size, style, place, the weather city", rif("Adding and arranging widgets")],
        ["Pinned apps and their order", rif("Working with apps on the taskbar")],
        ["Volume level (not the mute)", rif("The volume control")],
        ["Last folders used to send and to receive files", rif("The transfer list")],
        ["Apps with " + ui("Compatibility") + " on", rif("Size and the Compatibility option")],
        ["How often each app was opened (for the " + ui("Frequent apps") + " widget)", "Counted by YASDE; only the app's identifier and the numbers are saved"],
    ], "«TAB» — What YASDE remembers for each phone")

S2 = p("Besides the files you ask for (screenshots and recordings in " + c("Pictures/YASDE") + ", downloads in your Downloads folder or the one you chose), YASDE writes on the PC only in two folders, which follow the XDG rules (if you set " + c("XDG_CONFIG_HOME") + " or "
       + c("XDG_CACHE_HOME") + " to an absolute path, those are used instead of " + c("~/.config") + " and " + c("~/.cache") + ").", lead=True) + \
    table(["File or folder", "Content"], [
        [c("~/.config/YASDE/preferenze.toml"), "General options, and the theme you chose (" + rif("Settings you can change by hand") + ")."],
        [c("~/.config/YASDE/themes/"), "Your own themes, one file each. YASDE never creates this folder: you do (" + rif("Adding a theme of your own") + ")."],
        [c("~/.config/YASDE/telefoni.toml"), "The phones YASDE knows: serial number, name, last address and when it was last seen. Used to reconnect."],
        [c("~/.config/YASDE/telefono-R5CT0000000.toml"), "Everything about one phone, in a file named after its serial number (the number shown here is made up)."],
        [c("~/.config/YASDE/chiave.pem"), "The PC's private key, which makes the phone trust this PC. Keep it private."],
        [c("~/.cache/YASDE"), "The wallpaper picture, as " + c("sfondo-<number>.png") + ", and a small image-loader file named " + c("yasde-pixbuf-<number>.cache") + ", which is renewed at each start."],
    ], "«TAB» — The files of YASDE") + ul([
        "Files are written safely: if the PC loses power during a save, you keep either the old file or the new one, never half of one. The folder is private to you.",
        "A file that cannot be read is not erased: it is renamed with the ending " + c(".illeggibile") + " and YASDE starts with default values.",
        "Wallpaper pictures that no phone file uses any more are removed from the cache at start.",
    ]) + note("on some systems " + c("~/.cache") + " is in memory and is emptied at each restart. Then a picture used as wallpaper is lost, and the wallpaper must be chosen again.", "Cache in memory.")

KEYS_DL = [
    ["accent", "The accent color: filled buttons and marks."],
    ["on-accent", "Text and icons placed on the accent color."],
    ["text", "The main text."],
    ["text-secondary", "The second level of text (less important)."],
    ["text-tertiary", "The third level of text (hints and small print)."],
    ["panel", "Background of pop-ups and panels."],
    ["launcher", "Background of the launcher."],
    ["dialog", "Background of dialogs."],
    ["border", "The thin border of a surface."],
    ["border-strong", "A stronger border."],
    ["border-dialog", "The border of dialogs."],
    ["separator", "The line between two groups of items."],
    ["hover", "A button when the pointer is over it (bar buttons)."],
    ["hover-row", "A list row when the pointer is over it."],
    ["hover-ghost", "A flat button when the pointer is over it."],
    ["item", "Background of the items inside panels."],
    ["field", "Background of text fields."],
    ["pill-off", "Background of a switch that is off."],
    ["close-hover", "A close button when the pointer is over it."],
    ["recording", "The mark shown while a recording runs."],
    ["widget", "Background of a widget card."],
    ["focus", "The ring that shows where the keyboard is."],
    ["field-text", "The text you type in a field."],
    ["border-ghost", "Border of an outlined flat button."],
    ["accent-disabled", "Background of a filled button that is disabled."],
    ["progress-track", "The empty part of a progress bar or slider."],
    ["error", "Text of an error message."],
    ["warning", "Text of a warning."],
    ["accent-text", "The accent color used for text and links."],
    ["on-accent-disabled", "Text on a disabled filled button."],
]

S_THEMES = p("A <b>theme</b> is a look for the whole of YASDE: the accent color, the text colors, the borders, the glow of the widgets and of the bar, "
             "the glass of the panels and of the app windows, and a wallpaper. It is a small text file. Themes exist from version 2.5. Three come with YASDE, and you can add as many as you like.", lead=True) + \
    table(["Theme", "What it looks like"], [
        [ui("Default"), "The standard look of YASDE, with the teal gradient wallpaper. It is the theme YASDE starts with."],
        [ui("Electric Blue"), "A deep blue gradient wallpaper and a cyan accent. The taskbar and the widgets get blue borders and a blue glow, and the taskbar a thin blue line and glow along its top edge. Windows, launcher, panels, menus and dialogs stay light glass (only their accent turns blue)."],
        [ui("Electric Blue Dark"), "The same blue wallpaper, accent, taskbar and widgets, and in addition dark glass with a cyan accent and blue edges for the launcher, the panels, the menus and the dialogs, and for the frames of the app windows (with a blue edge and glow)."],
    ], "«TAB» — The three themes that come with YASDE") + shot("theme-electric-blue-dark.png", "«FIG» — The desktop with the Electric Blue Dark theme and an app window open") + ul([
        "<b>Where to choose.</b> Open the menu with three lines at the left end of the title bar (the same one that lists the phones, " + rif("Switching between phones") + "). "
        "Under the phones, a section called " + ui("Theme") + " lists the themes, and a check mark shows the one in use. Click a name.",
        "<b>At once, and for good.</b> The new look appears immediately, without restarting. YASDE remembers the choice for all phones and uses it at the next start. "
        "The list is read again each time the menu opens, so a theme you have just added appears at the next opening.",
        "<b>The wallpaper changes too.</b> Choosing a theme puts the wallpaper of that theme on the desktop of the phone you are using, in place of the color or the picture shown before. "
        "If the phone has only just connected, the wallpaper may arrive a moment after the look. "
        "A picture you had chosen is not erased: pick it again with " + ui("Change wallpaper…") + " (" + rif("The wallpaper") + "). "
        "After that you can choose any wallpaper you like, and it stays: opening YASDE again does not put the theme's wallpaper back.",
        "<b>Other phones.</b> Only the phone in use changes its wallpaper. A phone YASDE has never seen starts with the wallpaper of the theme in use; "
        "a phone it already knows keeps its own wallpaper until you choose a theme while that phone is the one in use. If no phone has been chosen yet, only the look changes. If the phone in use is not connected at that moment, its wallpaper changes too (at once, or as soon as it connects).",
        "<b>What a theme does not change.</b> Shapes, sizes, the layout and the fonts are the same in every theme, and so are the colors that carry data in the widgets "
        "(the ring of the battery, the line of the weather, the alarm).",
    ])

S_OWN = p("A theme of your own is one text file. You write it with a text editor (the example and the tables below tell you what to write), then bring it into YASDE from the menu. You can use any text editor.", lead=True) + \
    h4("Import it from the menu (the easy way)") + steps([
        "Write your theme in a file with the ending " + c(".toml") + ", for example " + c("sunset.toml") + ", anywhere you like (your Documents folder, for example).",
        "Open the menu with three lines at the left end of the title bar. Under the list of themes, click " + ui("Import theme…") + ". It works also when no phone is connected.",
        "The file chooser of your system opens. It shows " + c("*.toml") + " files; choose " + ui("All files") + " to see every file. Pick your file. If you change your mind, cancel: nothing happens.",
        "If the file is a good theme, YASDE copies it, uses it at once (look and wallpaper, exactly as if you had chosen it from the list) and shows " + ui("Theme imported") + ". From now on it is in the " + ui("Theme") + " list.",
    ]) + ul([
        "If the file is on a network share, copy it to a local folder first. A file that is not a good theme (it has no valid name line, has a mistake in the format, is empty, is over 64 KiB or cannot be read) shows " + ui("This file is not a valid theme") + ", and nothing is copied. If the copy cannot be written you see " + ui("The theme could not be saved") + ", and nothing changes.",
        "YASDE keeps a copy of your file; the original stays where it is. The copy takes its name from the file name: it is made small letters, every other character becomes a dash, and a name with nothing usable becomes " + c("theme") + " (so " + c("My Sunset!.toml") + " gives " + c("my-sunset") + "). If that name is one of the three included themes, a " + c("-2") + " (then " + c("-3") + ", and so on) is added.",
        "<b>To change a theme you imported</b>, edit your file and import it again: the new copy replaces the old one (the same file name gives the same theme). The theme is then used at once, wallpaper included.",
        "<b>To remove a theme</b>, delete its file from the folder " + c("~/.config/YASDE/themes") + " (the menu has no entry for it). The list is read again when you open the menu.",
    ]) + h4("Or put the file in the folder by hand") + steps([
        "Create the folder " + c("~/.config/YASDE/themes") + " if it does not exist (if you set " + c("XDG_CONFIG_HOME") + ", it is the " + c("themes") + " folder inside the " + c("YASDE") + " folder there). YASDE creates it by itself the first time you import a theme.",
        "Put the text file in it, named after your theme with the ending " + c(".toml") + ", for example " + c("sunset.toml") + ".",
        "Open the menu with three lines: the theme is in the " + ui("Theme") + " list. Click it.",
    ]) + p("You can edit a file in that folder while YASDE is running: YASDE only reads it. <b>The name of a file in that folder</b> must be made only of small letters " + c("a") + "–" + c("z") + ", digits and dashes, at most 48 characters before " + c(".toml") + " "
      "(" + c("sunset.toml") + " and " + c("night-owl-2.toml") + " are good; " + c("Sunset.toml") + " and " + c("my theme.toml") + " are not). A file with another name is not a theme and is skipped without a message. "
      "A file named like one of the three themes of YASDE (" + c("default.toml") + ", " + c("electric-blue.toml") + ", " + c("electric-blue-dark.toml") + ") is ignored: the included themes cannot be replaced. "
      "The file must be a normal file of yours, up to 64 KiB (a link to another file is not followed). Your themes are listed after the included ones, in alphabetical order of their names, and YASDE lists at most 64 themes in all.") + \
    code('# ~/.config/YASDE/themes/sunset.toml\n'
         '# Only name is required. Every other line is optional:\n'
         '# what you leave out is taken from the Default theme.\n'
         'name = "Sunset"                 # the name shown in the menu (1 to 63 bytes; a letter with an accent counts as two)\n'
         '\n'
         '[wallpaper]                     # the gradient put on the desktop\n'
         'from = "#2b1055"                # first color\n'
         'to = "#d9622b"                  # second color\n'
         'direction = "vertical"          # diagonal, vertical, horizontal or diagonal-reverse\n'
         '\n'
         '[dark]                          # bar, widgets, the base of the window\n'
         'accent = "#ffb454"\n'
         'accent-text = "#ffb454"\n'
         '\n'
         '[window]                        # the frame of app windows\n'
         'edge = "#ffd9a8cc"              # #rrggbbaa: the last two digits are the opacity\n'
         'glow = "#ff9a3c59"\n'
         '\n'
         '[shell]\n'
         'bar-glow = "#ff9a3c59"          # glow along the top of the taskbar',
         "text", "A complete small theme: sunset.toml") + \
    p("<b>How colors are written.</b> Always in quotes, starting with " + c("#") + ": " + c("#rrggbb") + " (red, green, blue, two hexadecimal digits each, capital or small letters) or "
      + c("#rrggbbaa") + " where " + c("aa") + " is the opacity (" + c("00") + " is invisible, " + c("ff") + " is solid). The two wallpaper colors take only the " + c("#rrggbb") + " form. "
      "Lines starting with " + c("#") + " are comments.") + \
    h4("The sections and their keys") + \
    p("A key you do not write keeps the value of the Default theme. Sections and keys that YASDE does not know are ignored.") + \
    p(c("[wallpaper]") + " is the gradient put on the desktop:") + \
    table(["Key", "Meaning"], [
        [c("from"), "First color of the gradient, " + c("#rrggbb") + "."],
        [c("to"), "Second color of the gradient, " + c("#rrggbb") + "."],
        [c("direction"), c("diagonal") + ", " + c("vertical") + ", " + c("horizontal") + " or " + c("diagonal-reverse") + "."],
    ], "«TAB» — Theme file: the wallpaper") + \
    p(c("[dark]") + " colors the dark surfaces: the base of the window, the taskbar and the widgets. " + c("[light]") + " colors the light surfaces: the launcher, the panels, the menus and the dialogs. "
      "Both sections use the same keys, listed once here; the last four are only in " + c("[dark]") + ".") + \
    table(["Key", "Meaning"], [[c(k), m] for k, m in KEYS_DL] + [
        [c("widget-border"), "Only in " + c("[dark]") + ": the thin border around a widget."],
        [c("widget-highlight"), "Only in " + c("[dark]") + ": the thin light line on the top edge of a widget."],
        [c("widget-glow"), "Only in " + c("[dark]") + ": the glow outside a widget."],
        [c("widget-inner-glow"), "Only in " + c("[dark]") + ": the glow inside a widget."],
    ], "«TAB» — Theme file: the keys of [dark] and [light]") + \
    p(c("[window]") + " is the glass frame of the windows of the apps. The keys with " + c("blur") + " are used when the graphics card can blur what lies behind the window; the others when it cannot. "
      "Windows that are not in front use the keys with " + c("inactive") + ".") + \
    table(["Key", "Meaning"], [
        [c("fill"), "Fill of the frame."],
        [c("fill-blur"), "Fill of the frame when what lies behind is blurred."],
        [c("fill-inactive"), "Fill of a window that is not in front."],
        [c("fill-blur-inactive"), "The same, with the blur behind."],
        [c("edge"), "The thin line along the edge of the frame."],
        [c("highlight"), "The thin light line on the top edge."],
        [c("text"), "Text in the title bar."],
        [c("text-secondary"), "Secondary text in the title bar."],
        [c("text-inactive"), "Text in the title bar of a window that is not in front."],
        [c("button-hover"), "A title-bar button when the pointer is over it."],
        [c("button-hover-highlight"), "Its light edge."],
        [c("button-hover-shadow"), "Its shadow."],
        [c("button-pressed"), "A title-bar button while it is pressed."],
        [c("close-symbol"), "The symbol of the close button."],
        [c("close"), "The close button when the pointer is over it."],
        [c("close-pressed"), "The close button while it is pressed."],
        [c("recording"), "The mark shown while a recording runs."],
        [c("focus"), "The ring that shows where the keyboard is."],
        [c("glow"), "The glow around the frame."],
        [c("glow-inactive"), "The glow around a window that is not in front."],
        [c("shadow"), "The color of the shadow under the frame."],
        [c("shadow-inactive"), "The shadow under a window that is not in front."],
    ], "«TAB» — Theme file: the keys of [window]") + \
    p(c("[shell]") + " holds colors of the YASDE window and of the taskbar:") + \
    table(["Key", "Meaning"], [
        [c("host-title"), "Title bar of the YASDE window."],
        [c("white"), "The white used for text on the cover that says the phone is locked or the connection was lost."],
        [c("veil"), "That cover itself."],
        [c("bar-highlight"), "The thin light line on the top edge of the taskbar."],
        [c("bar-glow"), "The glow above the taskbar."],
        [c("host-background"), "Background of the YASDE window. No part of the look uses it today."],
        [c("bar"), "Solid color of the bar. No part of the look uses it today: the bar takes its fill from " + c("[bar]") + "."],
        [c("title-active"), "Title of the active window. No part of the look uses it today."],
        [c("title-inactive"), "Title of a window that is not active. No part of the look uses it today."],
    ], "«TAB» — Theme file: the keys of [shell]") + \
    p(c("[bar]") + " is the fill of the taskbar:") + \
    table(["Key", "Meaning"], [
        [c("fill"), "Fill of the bar when nothing is blurred behind it."],
        [c("fill-blur"), "Fill of the bar when what lies behind it is blurred."],
    ], "«TAB» — Theme file: the keys of [bar]") + \
    h4("If a theme file is wrong") + ul([
        "YASDE never stops because of a theme. A key that is missing, has the wrong kind of value, or has a color written badly takes the value of the Default theme; the other keys of the file still count.",
        "A file that cannot be read as a theme at all (a line with a mistake in the format, no " + c("name") + ", a name that is empty or has control characters, or a file over 64 KiB) is left out of the menu, and no message is shown.",
        "YASDE checks that the file is well written, not that it looks good: dark text on a dark panel is read without complaint. If a theme turns out unreadable, open the menu and choose " + ui("Default") + ", or delete the file.",
        "If the theme in use is no longer there when YASDE starts, it starts with Default.",
        "After you change the file of the theme in use, choose that theme again (or restart YASDE) to see the change; remember that choosing a theme also puts its wallpaper on the desktop.",
    ])

S3 = p("Close YASDE before editing a file: it saves its own copy when it closes and would overwrite yours. The files are plain text with lines such as " + c("name = value") + " under headings in square brackets. The names are in Italian (the theme files of the section above are the exception: their keys are in English).", lead=True) + \
    code("[generale]\nesc_indietro = true\navvisi = true\ncartella_ricevuti = \"\"\nwidget_nascosti = false\nriapri_dove_eri = false\n\n[shell]\nscala_automatica = true\nscala = 1.0\ntema = \"default\"",
         "text", "preferenze.toml: the options and their default values") + table(["Line", "Effect"], [
    [c("esc_indietro"), "true: the Esc key is “Back” in an app window."],
    [c("avvisi"), "true: new notifications are also sent to the PC's notification system when the YASDE window is not in front."],
    [c("cartella_ricevuti"), "Starting folder for downloaded files. Empty: your Downloads folder. A folder chosen in the download panel for a phone wins."],
    [c("widget_nascosti"), "true: no widget is shown on the desktop."],
    [c("riapri_dove_eri"), "true: windows reopen at their last place and size. Default false."],
    [c("tema") + " under " + c("[shell]"), "The theme in use: the name of its file without " + c(".toml") + ". The menu writes it for you (" + rif("Themes") + "). If it names a theme that does not exist, YASDE uses " + c("default") + "."],
    [c("scala_automatica"), "true: YASDE follows the PC's display scale. With false, " + c("scala") + " (between 0.5 and 4.0) is used."],
    [c("densita") + " under " + c("[app]") + " in a phone file", "0 (default): automatic, as in " + rif("Size and the Compatibility option") + ". A value between 72 and 960 forces one fixed density for every app of that phone; an invalid value goes back to 0."],
], "«TAB» — Options you can change by hand") + \
    p("The line " + c("lingua") + " is read and ignored: the program is always in English.")

CHAPTER = ("Settings and where YASDE keeps its data", [
    ("What YASDE remembers", S1),
    ("Where YASDE keeps its data", S2),
    ("Themes", S_THEMES),
    ("Adding a theme of your own", S_OWN),
    ("Settings you can change by hand", S3),
])
