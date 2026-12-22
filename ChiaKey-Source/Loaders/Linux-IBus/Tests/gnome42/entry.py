# A window with one text box that takes focus, so the input method gets an
# input context and GNOME Shell receives the engine's menu.
import gi
gi.require_version("Gtk", "3.0")
from gi.repository import Gtk, GLib

window = Gtk.Window(title="chiakey probe")
entry = Gtk.Entry()
window.add(entry)
window.set_default_size(400, 80)
window.show_all()
window.present()
entry.grab_focus()
GLib.timeout_add_seconds(40, Gtk.main_quit)
Gtk.main()
