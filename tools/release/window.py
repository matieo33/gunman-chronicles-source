"""The installer's window. install.py does the work; this shows it, in the colours of the original's menu.
All of it is drawn here: the download holds no art of the game.
"""
import ctypes
import os
import queue
import random
import threading
import tkinter as tk
from tkinter import filedialog, messagebox

SPACE = "#0b0a16"       # behind everything
PANEL = "#141225"
FIELD = "#1b1830"
EDGE = "#322d52"
TEXT = "#d9d6e8"
DIM = "#8b86a6"
TEAL = "#6fe3da"        # the menu's words
RED = "#c8555a"         # the menu's words that are greyed out
ORANGE = "#f29422"      # the menu's two little buttons
BODY, SMALL, HEAD = ("Segoe UI", 10), ("Segoe UI", 9), ("Bahnschrift SemiBold", 11)


def show(installer):
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)      # sharp on scaled screens
    except (AttributeError, OSError):
        pass
    Window(installer).root.mainloop()


class Button(tk.Canvas):
    """A button with two cut corners, like a plate on a console."""

    def __init__(self, parent, text, command, s, wide, tall=30, main=False, back=SPACE):
        super().__init__(parent, width=int(wide * s), height=int(tall * s), bg=back, highlightthickness=0, takefocus=1)
        w, h, c = int(wide * s) - 1, int(tall * s) - 1, int(9 * s)
        self.command, self.main, self.on, self.over = command, main, True, False
        self.plate = self.create_polygon(c, 0, w, 0, w, h - c, w - c, h, 0, h, 0, c)
        self.words = self.create_text(w // 2, h // 2, text=text, font=("Bahnschrift SemiBold", 14 if main else 10))
        for event, over in (("<Enter>", True), ("<Leave>", False), ("<FocusIn>", True), ("<FocusOut>", False)):
            self.bind(event, lambda e, over=over: self.paint(over))
        for event in ("<ButtonRelease-1>", "<Return>", "<space>"):
            self.bind(event, lambda e: self.on and self.command())
        self.paint(False)

    def paint(self, over):
        self.over = over
        lit = over and self.on
        if not self.on:
            fill, edge, ink = PANEL, EDGE, DIM
        elif self.main:
            fill = "#ffac45" if lit else ORANGE
            edge, ink = fill, "#1b1005"
        else:
            fill, edge, ink = ("#242043" if lit else FIELD), (TEAL if lit else EDGE), (TEAL if lit else TEXT)
        self.itemconfigure(self.plate, fill=fill, outline=edge)
        self.itemconfigure(self.words, fill=ink)
        self.configure(cursor="hand2" if self.on else "")

    def set(self, text=None, on=None, command=None):
        if text is not None:
            self.itemconfigure(self.words, text=text)
        if on is not None:
            self.on = on
        if command is not None:
            self.command = command
        self.paint(self.over)


class Check(tk.Frame):
    def __init__(self, parent, text, variable, s, command=lambda: None):
        super().__init__(parent, bg=SPACE)
        self.variable, self.command, self.on = variable, command, True
        size = int(16 * s)
        self.box = tk.Canvas(self, width=size, height=size, bg=SPACE, highlightthickness=0, takefocus=1)
        self.label = tk.Label(self, text=text, bg=SPACE, fg=TEXT, font=BODY)
        self.box.pack(side="left")
        self.label.pack(side="left", padx=(int(8 * s), 0))
        for widget in (self.box, self.label):
            widget.bind("<ButtonRelease-1>", self.flip)
            widget.configure(cursor="hand2")
        self.box.bind("<space>", self.flip)
        self.box.bind("<FocusIn>", lambda e: self.paint(True))
        self.box.bind("<FocusOut>", lambda e: self.paint(False))
        self.size = size
        self.paint()

    def flip(self, event=None):
        if self.on:
            self.variable.set(not self.variable.get())
            self.paint()
            self.command()

    def paint(self, focus=False):
        n = self.size - 1
        self.box.delete("all")
        self.box.create_rectangle(0, 0, n, n, fill=FIELD, outline=TEAL if focus else EDGE)
        if self.variable.get():
            self.box.create_rectangle(n // 4, n // 4, n - n // 4 + 1, n - n // 4 + 1, fill=TEAL if self.on else DIM, outline="")
        self.label.configure(fg=TEXT if self.on else DIM)

    def enable(self, on):
        self.on = on
        self.paint()


class Window:
    def __init__(self, installer):
        self.installer = installer
        self.root = root = tk.Tk()
        s = self.s = max(1.0, root.winfo_fpixels("1i") / 96)
        root.title("Gunman Chronicles: Source - Setup")
        root.configure(bg=SPACE)
        self.icon = tk.PhotoImage(width=32, height=32)          # ours: a ringed planet in place of Tk's feather
        for y in range(32):
            for x in range(32):
                body = (x - 16) ** 2 + (y - 16) ** 2 <= 81
                ring = 0.7 < ((x - 16 + y - 16) / 21) ** 2 + ((x - y) / 8) ** 2 < 1.25
                if body or ring:
                    self.icon.put(TEAL if ring else ORANGE, (x, y))
        root.iconphoto(True, self.icon)
        root.resizable(False, False)
        self.news = queue.Queue()
        self.busy, self.played = False, None
        self.width = 660
        self.header()

        body = tk.Frame(root, bg=SPACE)
        body.pack(fill="x", padx=self.px(24), pady=(self.px(8), 0))
        body.columnconfigure(0, weight=1)
        self.source, self.target = tk.StringVar(), tk.StringVar(value=r"C:\Games\Gunman Chronicles Source")
        self.own_target = self.target.get()
        self.mods, self.library = tk.BooleanVar(value=False), tk.BooleanVar(value=False)
        self.section(body, 0, "YOUR COPY OF THE GAME", "Its folder, or the CD. It is only read.")
        self.source_field, self.source_button = self.field(body, 1, self.source)
        self.section(body, 2, "INSTALL TO", "A new or empty folder")
        self.target_field, self.target_button = self.field(body, 3, self.target)
        steam = installer.find_steam()
        self.mods_check = Check(body, "Install straight into Steam's sourcemods folder", self.mods, s, self.to_sourcemods)
        self.mods_check.grid(row=4, column=0, columnspan=2, sticky="w", pady=(self.px(8), 0))
        self.library_check = Check(body, "Add to my Steam library", self.library, s)
        self.library_check.grid(row=5, column=0, columnspan=2, sticky="w", pady=(self.px(3), 0))
        self.leads = installer.library_link()
        if not steam:
            self.mods_check.enable(False)
            self.library_check.enable(False)
        elif self.leads:
            self.library_check.enable(False)
            self.library_check.label.configure(text="Add to my Steam library (it already has one, from " + str(self.leads) + ")")
        else:
            self.library.set(True)
            self.library_check.paint()

        card = tk.Frame(root, bg=PANEL, highlightbackground=EDGE, highlightthickness=1)
        card.pack(fill="x", padx=self.px(24), pady=(self.px(14), 0))
        self.lamp = tk.Canvas(card, width=self.px(10), height=self.px(10), bg=PANEL, highlightthickness=0)
        self.lamp.pack(side="left", padx=(self.px(12), self.px(8)), pady=self.px(14))
        self.about = tk.Label(card, bg=PANEL, fg=TEXT, font=SMALL, justify="left", anchor="w", wraplength=self.px(420))
        self.about.pack(side="left", fill="x", expand=True)
        self.sdk_button = Button(card, "", lambda: None, s, 150, back=PANEL)

        log_frame = tk.Frame(root, bg=EDGE)
        log_frame.pack(fill="x", padx=self.px(24), pady=(self.px(10), 0))
        self.log = tk.Text(log_frame, height=10, bg="#07060e", fg=DIM, font=("Consolas", 9), relief="flat", wrap="word",
                           padx=self.px(10), pady=self.px(8), state="disabled", cursor="arrow", width=10)
        self.log.pack(fill="x", padx=1, pady=1)
        for tag, colour in (("good", TEAL), ("bad", RED), ("warn", ORANGE)):
            self.log.tag_configure(tag, foreground=colour)

        self.bar = tk.Canvas(root, height=self.px(6), bg=FIELD, highlightthickness=0)
        self.bar.pack(fill="x", padx=self.px(24), pady=(self.px(12), 0))
        self.fill = self.bar.create_rectangle(0, 0, 0, self.px(6), fill=TEAL, outline="")

        foot = tk.Frame(root, bg=SPACE)
        foot.pack(fill="x", padx=self.px(24), pady=self.px(14))
        self.folder_button = Button(foot, "Open folder", lambda: self.open(""), s, 110)
        self.log_button = Button(foot, "Open log", lambda: self.open("install.log"), s, 90)
        self.folder_button.pack(side="left")
        self.log_button.pack(side="left", padx=self.px(8))
        self.main = Button(foot, "INSTALL", self.start, s, 170, 42, main=True)
        self.main.pack(side="right")
        self.status = tk.Label(foot, text="", bg=SPACE, fg=DIM, font=SMALL, anchor="e")
        self.status.pack(side="right", fill="x", expand=True, padx=self.px(12))
        for button in (self.folder_button, self.log_button):
            button.set(on=False)

        self.say_line("Ready. Choose your game, then press Install.")
        self.shown_state = None
        self.check_sdk()
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.dark_title()
        self.poll()

    def px(self, n):
        return int(n * self.s)

    def header(self):
        w, h = self.px(self.width), self.px(118)
        c = tk.Canvas(self.root, width=w, height=h, bg=SPACE, highlightthickness=0)
        c.pack()
        for i in range(14, 0, -1):                          # a far galaxy, off to the right
            mix = 1 - i / 15
            colour = "#%02x%02x%02x" % (int(11 + 62 * mix ** 2), int(10 + 44 * mix ** 2), int(22 + 96 * mix ** 2))
            c.create_oval(w * 0.77 - i * 17 * self.s, h * 0.5 - i * 4 * self.s, w * 0.77 + i * 17 * self.s,
                          h * 0.5 + i * 4 * self.s, fill=colour, outline="")
        dice = random.Random(2000)
        for _ in range(170):
            x, y, size = dice.random() * w, dice.random() * h, dice.choice((1, 1, 1, 2)) * self.s
            c.create_rectangle(x, y, x + size, y + size, fill=dice.choice(("#5d5a7d", "#8f8cb0", "#d9d6e8")), outline="")
        x = self.px(24)
        c.create_text(x + self.px(2), self.px(50), text="GUNMAN", anchor="w", font=("Bahnschrift Condensed", 36, "bold"), fill="#000000")
        c.create_text(x, self.px(48), text="GUNMAN", anchor="w", font=("Bahnschrift Condensed", 36, "bold"), fill="#eceaf6")
        c.create_text(x + self.px(2), self.px(88), text="C H R O N I C L E S  :  S O U R C E", anchor="w", font=HEAD, fill=TEAL)
        c.create_text(w - x, self.px(100), text="unofficial fan port", anchor="e", font=SMALL, fill=DIM)
        c.create_line(0, h - 1, w, h - 1, fill=EDGE)
        c.create_line(x, h - 1, x + self.px(190), h - 1, fill=ORANGE, width=self.px(2))

    def section(self, parent, row, title, hint):
        line = tk.Frame(parent, bg=SPACE)
        line.grid(row=row, column=0, columnspan=2, sticky="w", pady=(self.px(8), self.px(4)))
        tk.Label(line, text=title, bg=SPACE, fg=TEAL, font=HEAD).pack(side="left")
        tk.Label(line, text=hint, bg=SPACE, fg=DIM, font=SMALL).pack(side="left", padx=self.px(10))

    def field(self, parent, row, variable):
        entry = tk.Entry(parent, textvariable=variable, bg=FIELD, fg=TEXT, insertbackground=TEAL, relief="flat", font=BODY,
                         highlightthickness=1, highlightbackground=EDGE, highlightcolor=TEAL, disabledbackground=PANEL,
                         disabledforeground=DIM)
        entry.grid(row=row, column=0, sticky="we", ipady=self.px(5))

        def browse():
            if chosen := filedialog.askdirectory(initialdir=variable.get() or None):
                variable.set(os.path.normpath(chosen))
        button = Button(parent, "Browse", browse, self.s, 90)
        button.grid(row=row, column=1, padx=(self.px(8), 0))
        return entry, button

    def to_sourcemods(self):
        if self.mods.get():
            self.own_target = self.target.get()
            self.target.set(os.path.normpath(self.installer.find_steam() / "steamapps/sourcemods" / self.installer.LINK_NAME))
        else:
            self.target.set(self.own_target)
        self.target_field.configure(state="disabled" if self.mods.get() else "normal")
        self.target_button.set(on=not self.mods.get())
        if not self.leads:
            if self.mods.get():
                self.library.set(True)
            self.library_check.enable(not self.mods.get())

    def check_sdk(self):
        """Looks again every few seconds, so that the card follows what is done in Steam."""
        state, _, about = self.installer.sdk_state()
        if state != self.shown_state:
            self.shown_state = state
            self.about.configure(text=about)
            self.lamp.delete("all")
            self.lamp.create_oval(0, 0, self.px(9), self.px(9), fill=TEAL if state == "ok" else ORANGE, outline="")
            app = self.installer.SDK_APP
            action = {"missing": ("Install in Steam", f"steam://install/{app}"),
                      "beta": ("Open properties", f"steam://gameproperties/{app}"),
                      "broken": ("Open properties", f"steam://gameproperties/{app}")}.get(state)
            if action:
                self.sdk_button.set(text=action[0], command=lambda link=action[1]: os.startfile(link))
                self.sdk_button.pack(side="right", padx=self.px(10))
            else:
                self.sdk_button.pack_forget()
        self.root.after(3000, self.check_sdk)

    def say_line(self, text, tag=None):
        self.log.configure(state="normal")
        self.log.insert("end", text + "\n", tag or ())
        self.log.configure(state="disabled")
        self.log.see("end")

    def open(self, name):
        try:
            os.startfile(os.path.join(self.target.get(), name))
        except OSError as error:
            self.say_line(str(error), "bad")

    def lock(self, locked):
        self.busy = locked
        for widget in (self.source_field, self.target_field):
            widget.configure(state="disabled" if locked else "normal")
        for button in (self.source_button, self.target_button):
            button.set(on=not locked)
        self.mods_check.enable(not locked and bool(self.installer.find_steam()))
        self.library_check.enable(not locked and not self.leads and not self.mods.get() and bool(self.installer.find_steam()))
        if not locked and self.mods.get():
            self.target_field.configure(state="disabled")
            self.target_button.set(on=False)

    def work(self, chosen, target, library):
        try:
            result = self.installer.install(chosen, target, library, lambda *a: self.news.put(("say", a)),
                                            lambda text: self.news.put(("line", text)))
            self.news.put(("done", result, target))
        except self.installer.Problem as problem:
            self.news.put(("failed", str(problem)))
        except Exception as error:
            self.news.put(("failed", f"Unexpected error: {error!r}"))

    def start(self):
        chosen, target = self.source.get().strip(), self.target.get().strip()
        if not chosen or not target:
            return self.say_line("Choose your game and the folder to install into first.", "warn")
        self.lock(True)
        self.main.set(text="WORKING...", on=False)
        threading.Thread(target=self.work, args=(chosen, target, self.library.get()), daemon=True).start()

    def play(self):
        os.startfile(os.path.join(self.played, "Gunman.exe"))
        self.root.destroy()

    def poll(self):
        for _ in range(200):
            if self.news.empty():
                break
            item = self.news.get()
            if item[0] == "line":
                self.say_line(item[1])
            elif item[0] == "say":
                text, done, of = item[1]
                self.status.configure(text=text)
                self.bar.coords(self.fill, 0, 0, self.bar.winfo_width() * done / of, self.px(6))
            else:
                self.lock(False)
                self.main.set(text="INSTALL", on=True, command=self.start)
                for button in (self.folder_button, self.log_button):
                    button.set(on=os.path.isdir(self.target.get()))
                if item[0] == "failed":
                    self.status.configure(text="Not installed")
                    self.say_line(item[1], "bad")
                else:
                    notes, complete = item[1]
                    for note in notes:
                        self.say_line(note, "warn")
                    if complete:
                        self.say_line("Installed. Start Steam, then press Play.", "good")
                        self.played = item[2]
                        self.main.set(text="PLAY", command=self.play)
        if self.root.winfo_exists():
            self.root.after(60, self.poll)

    def close(self):
        if not self.busy or messagebox.askyesno("Setup", "Stop the installation? The folder will be incomplete."):
            self.root.destroy()

    def dark_title(self):
        self.root.update_idletasks()
        on = ctypes.c_int(1)
        try:
            handle = ctypes.windll.user32.GetParent(self.root.winfo_id())
            ctypes.windll.dwmapi.DwmSetWindowAttribute(handle, 20, ctypes.byref(on), 4)
        except (AttributeError, OSError):
            pass
