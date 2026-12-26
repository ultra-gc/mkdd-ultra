"""The retail disc (USA, GM4E01): its courses, where main.dol keeps what differs per page, and the page file names."""

# A page's slots, in menu order: 16 race courses by cup, then the 6 battle stages
COURSES = ("Luigi", "Peach", "BabyLuigi", "Desert", "Nokonoko", "Mario", "Daisy", "Waluigi",
           "Snow", "Patapata", "Yoshi", "Donkey", "Wario", "Diddy", "Koopa", "Rainbow",
           "Mini7", "Mini2", "Mini3", "Mini8", "Mini1", "Mini5")
RACE_COURSES = 16
COURSE_NAMES = {
    "Luigi": "Luigi Circuit", "Peach": "Peach Beach", "BabyLuigi": "Baby Park", "Desert": "Dry Dry Desert",
    "Nokonoko": "Mushroom Bridge", "Mario": "Mario Circuit", "Daisy": "Daisy Cruiser", "Waluigi": "Waluigi Stadium",
    "Snow": "Sherbet Land", "Patapata": "Mushroom City", "Yoshi": "Yoshi Circuit", "Donkey": "DK Mountain",
    "Wario": "Wario Colosseum", "Diddy": "Dino Dino Jungle", "Koopa": "Bowser's Castle", "Rainbow": "Rainbow Road",
    "Mini7": "Cookie Land", "Mini2": "Nintendo GameCube", "Mini3": "Block City", "Mini8": "Pipe Plaza",
    "Mini1": "Luigi's Mansion", "Mini5": "Tilt-A-Kart",
}
# Also the music ID in a BOL. The game picks a course's stream by it, whichever course is there
COURSE_IDS = {
    "Luigi": 0x24, "Peach": 0x22, "BabyLuigi": 0x21, "Desert": 0x32, "Nokonoko": 0x28, "Mario": 0x25, "Daisy": 0x23,
    "Waluigi": 0x2A, "Snow": 0x33, "Patapata": 0x29, "Yoshi": 0x26, "Donkey": 0x2D, "Wario": 0x2B, "Diddy": 0x2C,
    "Koopa": 0x2F, "Rainbow": 0x31, "Mini7": 0x3A, "Mini2": 0x35, "Mini3": 0x36, "Mini8": 0x3B, "Mini1": 0x34,
    "Mini5": 0x38,
}
# Each minimap's four corners as floats, and the li with its orientation. Retail Pipe Plaza reads Tilt-a-Kart's;
# dol_patch.py fixes that.
MINIMAP_CORNERS = {
    "Luigi": 0x803CDE5C, "Peach": 0x803CDE0C, "BabyLuigi": 0x803CDDEC, "Desert": 0x803CDF84, "Nokonoko": 0x803CDEB0,
    "Mario": 0x803CDE74, "Daisy": 0x803CDE34, "Waluigi": 0x803CDEE8, "Snow": 0x803CDFA4, "Patapata": 0x803CDEC8,
    "Yoshi": 0x803CDE90, "Donkey": 0x803CDF40, "Wario": 0x803CDF0C, "Diddy": 0x803CDF28, "Koopa": 0x803CDF5C,
    "Rainbow": 0x803CDF70, "Mini7": 0x803CDFF4, "Mini2": 0x803CDFC4, "Mini3": 0x803CDFD4, "Mini8": 0x803CE004,
    "Mini1": 0x803CDFB4, "Mini5": 0x803CDFE4,
}
MINIMAP_ORIENTATIONS = {
    "Luigi": 0x801420D8, "Peach": 0x80141EE0, "BabyLuigi": 0x80141E14, "Desert": 0x8014299C, "Nokonoko": 0x8014233C,
    "Mario": 0x801421A4, "Daisy": 0x8014200C, "Waluigi": 0x801424D4, "Snow": 0x80142A68, "Patapata": 0x80142408,
    "Yoshi": 0x80142270, "Donkey": 0x80142738, "Wario": 0x801425A0, "Diddy": 0x8014266C, "Koopa": 0x80142804,
    "Rainbow": 0x801428D0, "Mini7": 0x80142C14, "Mini2": 0x80142B6C, "Mini3": 0x80142BA4, "Mini8": 0x80142C4C,
    "Mini1": 0x80142B34, "Mini5": 0x80142BDC,
}
# Menu preview sizes, CMPR
RACE_PREVIEW, BATTLE_PREVIEW = (256, 184), (192, 136)
