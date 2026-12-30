"""Writes src/LoginScreens/art/login.ui and server.ui from the client's own login_safe.ui and severselect_new.ui.

Only positions, sizes and pictures change; control types, ids and order stay, because the client finds its controls by them.
The pictures are left out: src/LoginScreens draws them.
Usage: python tools/make_login_screens_layout.py <client root>
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'RohanMapServ_Hook', 'tools'))
sys.dont_write_bytecode = True
import uifile  # noqa: E402

ROOT = os.path.join(sys.argv[1], 'bitmaps', 'interface4', 'ui')
OUT = os.path.join(HERE, '..', 'src', 'LoginScreens', 'art')


def load(name):
    return uifile.parse(open(os.path.join(ROOT, name), 'rb').read())


def place(control, x, y, w, h):
    control.pos, control.size = (x, y), (w, h)


def save(layout, name):
    data = uifile.serialize(layout)
    assert uifile.serialize(uifile.parse(data)) == data
    with open(os.path.join(OUT, name), 'wb') as f:
        f.write(data)
    print('wrote', name, len(data))


login = load('login_safe.ui')
login.groups[0] = []  # the four background tiles
check, enter, leave, name, password = login.groups[1]
assert [c.type for c in login.groups[1]] == [5, 0, 0, 7, 7]
place(check, 150, 676, 72, 20)          # box and the words "Save ID"
for image in check.children:            # must stay: the client draws child 3 without a check (0x4EDD60)
    image.extra['image'] = 0
place(enter, 701, 620, 174, 44)
place(leave, 31, 704, 85, 33)
enter.children, leave.children = [], []
place(name, 163, 633, 236, 20)
place(password, 439, 633, 236, 20)
save(login, 'login.ui')

server = load('severselect_new.ui')
server.groups[0] = []
start, back, table = server.groups[1]
assert [c.type for c in server.groups[1]] == [0, 0, 11]
place(start, 520, 681, 164, 43)         # id 1 enters the chosen server, id 2 goes back (0x88C120)
place(back, 340, 681, 164, 43)
start.children, back.children = [], []
place(table, 178, 521, 668, 146)
marker, scroll, heads, columns = table.children[:4]
marker.children = []                    # the chosen row, drawn by us
place(marker, 9, 32, 630, 29)
place(heads, 0, 0, 668, 26)
place(columns, 1, 28, 640, 118)
X = [(13, 80), (104, 160), (268, 280), (552, 85)]
for head, (x, w) in zip(heads.children, X):
    place(head, x, 0, w, 26)
    head.children = []                  # the headings are in the picture
for column, (x, w) in zip(columns.children, X):
    place(column, x, 2, w, 29)
# scrollbar: same parts, shorter
place(scroll, 644, 28, 21, 116)
up, down, track, thumb = scroll.children[:4]
place(down, 0, 99, 21, 17)
place(track, 0, 17, 21, 82)
place(thumb, 0, 18, 20, 80)
scroll.children[7].pos = (0, 99)
save(server, 'server.ui')
