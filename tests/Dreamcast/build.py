#!/usr/bin/env python3
"""Builds the Dreamcast test programs from src/ into programs.zip (needs sh-elf-gcc, arm-none-eabi-gcc and their binutils, and MAME's
chdman).

  python3 tests/Dreamcast/build.py [folder for the files]

The programs are ELF files, which the core can open. One of them is also on discs, in all the formats that the core can read: with
the built-in BIOS, nothing from Sega is needed (and nothing is here: the discs only have the text that says that they are for this
console, and their own code to start the program).

The results are in the repository: this is only needed after a change in src/. Another version of the compiler can make
other programs, then the results in expected.txt must be recorded again.
"""
import importlib.util, math, os, shutil, struct, subprocess, sys, tempfile, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "src")

#The sectors of the discs are made like those of the Saturn's
spec = importlib.util.spec_from_file_location("saturn_build", os.path.join(HERE, "..", "Saturn", "build.py"))
saturn = importlib.util.module_from_spec(spec)
sys.dont_write_bytecode = True
spec.loader.exec_module(saturn)

#Values of TEST in main.c
PROGRAMS = ["polygons", "picture", "input", "sound", "disc", "memory"]

FILE_SECTORS = 400 #DATA.BIN
MUSIC_SECTORS = 225 #3 seconds
SILENCE = 150 #sectors between a data track and the next music track


def run(*command, **options):
	return subprocess.run(command, check=True, **options)


def build_sound_program(folder):
	base = os.path.join(folder, "sound")
	run("arm-none-eabi-as", "-mcpu=arm7di", "-o", base + ".o", os.path.join(SRC, "sound.s"))
	run("arm-none-eabi-ld", "-Ttext=0", "-o", base + ".elf", base + ".o", stderr=subprocess.DEVNULL)
	run("arm-none-eabi-objcopy", "-O", "binary", base + ".elf", base + ".bin")
	with open(base + ".bin", "rb") as f:
		data = f.read()
	with open(os.path.join(folder, "sound.inc"), "w") as f:
		f.write(",".join(str(byte) for byte in data + bytes(-len(data) % 4)))


def build_program(name, folder):
	path = os.path.join(folder, "program.elf")
	flags = ["-ml", "-m4-single-only", "-O2", "-ffreestanding", "-nostdlib", "-fno-builtin", "-Wall", "-Wextra", "-Wno-main", "-Wno-unused-function"]
	run("sh-elf-gcc", *flags, "-DTEST=%d" % PROGRAMS.index(name), "-I", folder, "-T", os.path.join(SRC, "test.ld"), os.path.join(SRC, "start.s"), os.path.join(SRC, "main.c"), "-lgcc", "-o", path)
	run("sh-elf-strip", path)
	run("sh-elf-objcopy", "-O", "binary", path, path + ".bin")
	with open(path, "rb") as f, open(path + ".bin", "rb") as b:
		return f.read(), b.read()


#---- Contents of the discs ----

def build_music():
	"""The left side is higher than the right one: 882 Hz and 441 Hz"""
	period = b"".join(struct.pack("<2h", round(8000 * math.sin(2 * math.pi * i / 50)), round(8000 * math.sin(2 * math.pi * i / 100))) for i in range(100))
	size = MUSIC_SECTORS * 2352
	return (period * (size // len(period) + 1))[:size]


def build_data_file():
	return b"".join(struct.pack("<1024H", *[(sector * 0x101 + i * 7) & 0xFFFF for i in range(1024)]) for sector in range(FILE_SECTORS))


def build_header(disc_type, number, count):
	"""The first 16 sectors of a disc: what it is, and the code that starts the program (in the memory at 8C010000)"""
	header = bytearray(b" " * 0x100)
	texts = (
		(0x00, "SEGA SEGAKATANA "), (0x10, "MESENCE TESTS"), (0x20, "0000 "), (0x25, disc_type), (0x2B, "%d/%d" % (number, count)), (0x30, "JUE"), (0x38, "E000F10"),
		(0x40, "TEST-0001"), (0x4A, "V1.000"), (0x50, "20261226"), (0x60, "1ST_READ.BIN"), (0x70, "MESENCE TESTS"), (0x80, "MESENCE TEST DISC"))
	for offset, text in texts:
		header[offset:offset + len(text)] = text.encode()
	data = header + bytes(0x8000 - len(header))
	#mov.l address, r0; jmp @r0; nop; nop; address: .long 0x8C010000
	data[0x300:0x30C] = struct.pack("<4HI", 0xD001, 0x402B, 0x0009, 0x0009, 0x8C010000)
	return bytes(data)


def both(value, size=4):
	return value.to_bytes(size, "little") + value.to_bytes(size, "big")


def build_directory_entry(name, sector, size, is_folder=False):
	name = name if isinstance(name, bytes) else name.encode()
	entry = b"\0" + both(sector) + both(size) + bytes([126, 12, 26, 0, 0, 0, 0]) + bytes([2 if is_folder else 0, 0, 0]) + both(1, 2) + bytes([len(name)]) + name
	entry += bytes((len(entry) + 1) % 2)
	return bytes([len(entry) + 1]) + entry


def build_file_system(header, first_sector, files, sector_count):
	"""ISO 9660. files: name, sector, size (they can be in another track)"""
	def pad(data):
		return data + bytes(-len(data) % 2048)

	table, folder = first_sector + 18, first_sector + 20
	root = build_directory_entry(b"\0", folder, 2048, True)
	path_entry = struct.pack("<BBIH", 1, 0, folder, 1) + b"\0\0"
	volume = b"\x01CD001\x01\0" + b" " * 32 + b"MESENCE_TEST".ljust(32) + bytes(8) + both(sector_count) + bytes(32) + both(1, 2) + both(1, 2) + both(2048, 2) + both(len(path_entry))
	volume += struct.pack("<II", table, 0) + struct.pack(">II", table + 1, 0) + root + b" " * (128 * 4 + 37 * 3) + b"2026122600000000\0" * 2 + b"0000000000000000\0" * 2 + b"\x01"
	result = header + pad(volume) + pad(b"\xFFCD001\x01")
	result += pad(path_entry) + pad(struct.pack(">BBIH", 1, 0, folder, 1) + b"\0\0")
	entries = root + build_directory_entry(b"\x01", folder, 2048, True)
	result += pad(entries + b"".join(build_directory_entry(name + ";1", sector, size) for name, sector, size in sorted(files)))
	assert len(result) == 21 * 2048
	return result


def split(data):
	data += bytes(-len(data) % 2048)
	return [data[i:i + 2048] for i in range(0, len(data), 2048)]


def build_raw(data, first_sector):
	return b"".join(saturn.build_raw_sector(sector, first_sector + 150 + i) for i, sector in enumerate(split(data)))


#---- Files ----

def build_gdrom_files(folder, program):
	"""GD-ROM with 5 tracks, like many games: the file system is in track 3, the files are in track 5"""
	music = build_music()
	files = [program + bytes(-len(program) % 2048), build_data_file()]
	track3, track4 = 45000, 45300 + SILENCE
	track5 = track4 + MUSIC_SECTORS + 225 #3 seconds before a data track
	entries = [("1ST_READ.BIN", track5, len(program)), ("DATA.BIN", track5 + len(files[0]) // 2048, len(files[1]))]
	content = b"".join(files)
	end = track5 + len(content) // 2048

	def write(name, data):
		with open(os.path.join(folder, name), "wb") as f:
			f.write(data)

	def build_track3(number, count):
		data = build_file_system(build_header("GD-ROM", number, count), track3, entries, end)
		return data + bytes(300 * 2048 - len(data))

	write("track01.bin", build_raw(bytes(300 * 2048), 0))
	write("track02.raw", music)
	write("track03.bin", build_raw(build_track3(1, 2), track3))
	write("track03b.bin", build_track3(2, 2))
	write("track04.raw", music)
	write("track05.iso", content)
	for number in (1, 2):
		lines = ["5", "1 0 4 2352 track01.bin 0", "2 %d 0 2352 track02.raw 0" % (300 + SILENCE)]
		lines += ["3 45000 4 2352 track03.bin 0" if number == 1 else "3 45000 4 2048 \"track03b.bin\" 0"]
		lines += ["4 %d 0 2352 track04.raw 0" % track4, "5 %d 4 2048 track05.iso 0" % track5]
		write("game (Disc %d).gdi" % number, "".join(line + "\r\n" for line in lines).encode())
	write("game.m3u", b"#Both discs\r\ngame (Disc 1).gdi\r\ngame (Disc 2).gdi\r\n")

	#The same disc with one .cue file, whose files also have the silence before the tracks
	write("cue03.bin", build_raw(build_track3(1, 1), track3))
	write("cue02.bin", bytes(SILENCE * 2352) + music)
	write("cue05.bin", build_raw(bytes(225 * 2048) + content, track5 - 225))
	cue = "REM SINGLE-DENSITY AREA\r\n"
	for number, name, mode, gap in ((1, "track01.bin", "MODE1/2352", 0), (2, "cue02.bin", "AUDIO", 2), (3, "cue03.bin", "MODE1/2352", 0), (4, "cue02.bin", "AUDIO", 2), (5, "cue05.bin", "MODE1/2352", 3)):
		if number == 3:
			cue += "REM HIGH-DENSITY AREA\r\n"
		cue += 'FILE "%s" BINARY\r\n  TRACK %02d %s\r\n' % (name, number, mode)
		if gap:
			cue += "    INDEX 00 00:00:00\r\n"
		cue += "    INDEX 01 00:%02d:00\r\n" % gap
	write("redump.cue", cue.encode())


def scramble(data):
	"""Programs on normal CDs have their blocks of 32 bytes in another order"""
	result = bytearray()
	seed = len(data) & 0xFFFF
	position = 0
	chunk = 2048 * 1024
	while chunk >= 32:
		while len(data) - position >= chunk:
			order = list(range(chunk // 32))
			for i in range(len(order) - 1, -1, -1):
				seed = (seed * 2109 + 9273) & 0x7FFF
				other = ((seed + 0xC000 & 0xFFFF) * i) >> 16
				order[i], order[other] = order[other], order[i]
				start = position + order[i] * 32
				result += data[start:start + 32]
			position += chunk
		chunk >>= 1
	return bytes(result) + data[position:]


def build_cdi(program):
	"""DiscJuggler: a CD with music in the first session, and the program in the second one (Mode 2)"""
	music = build_music()
	first = 11702
	program = scramble(program + bytes(-len(program) % 2048))
	data = build_data_file()
	entries = [("1ST_READ.BIN", first + 21, len(program)), ("DATA.BIN", first + 21 + len(program) // 2048, len(data))]
	content = build_file_system(build_header("CD-ROM", 1, 1), first, entries, first + 21 + (len(program) + len(data)) // 2048) + program + data
	sectors = split(content)
	subheader = bytes([0, 0, 8, 0]) * 2

	result = bytes(SILENCE * 2352) + music + bytes(150 * 2336) + b"".join(subheader + sector + bytes(280) for sector in sectors)
	offset = len(result)
	mark = b"\0\0\x01\0\0\0\xFF\xFF\xFF\xFF"
	result += struct.pack("<H", 2)
	for start, length, mode, size_code in ((0, MUSIC_SECTORS, 0, 2), (first, len(sectors), 2, 1)):
		name = b"test.cdi"
		result += struct.pack("<H", 1)
		result += bytes(4) + mark * 2 + bytes(4) + bytes([len(name)]) + name + bytes(11 + 4 + 4) + bytes(4) + bytes(2)
		result += struct.pack("<II", 150, length) + bytes(6) + struct.pack("<I", mode) + bytes(12) + struct.pack("<II", start, length + 150) + bytes(16)
		result += struct.pack("<I", size_code) + bytes(29) + bytes(5) + bytes(4)
		result += bytes(4 + 8 + 1)
	return result + struct.pack("<II", 0x80000005, offset)


def main():
	with tempfile.TemporaryDirectory() as temp:
		folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(temp, "files")
		os.makedirs(folder, exist_ok=True)
		build_sound_program(temp)
		for name in PROGRAMS:
			elf, binary = build_program(name, temp)
			if name == "disc":
				build_gdrom_files(folder, binary)
				with open(os.path.join(folder, "homebrew.cdi"), "wb") as f:
					f.write(build_cdi(binary))
				chd = os.path.join(folder, "compressed.chd")
				if os.path.exists(chd):
					os.remove(chd)
				run("chdman", "createcd", "-i", os.path.join(folder, "game (Disc 1).gdi"), "-o", chd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
			else:
				with open(os.path.join(folder, name + ".elf"), "wb") as f:
					f.write(elf)

		with zipfile.ZipFile(os.path.join(HERE, "programs.zip"), "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
			for name in sorted(os.listdir(folder)):
				info = zipfile.ZipInfo(name, (2026, 12, 26, 0, 0, 0))
				info.compress_type = zipfile.ZIP_DEFLATED
				with open(os.path.join(folder, name), "rb") as f:
					archive.writestr(info, f.read(), compresslevel=9)
		print("%d files, programs.zip: %d bytes" % (len(os.listdir(folder)), os.path.getsize(os.path.join(HERE, "programs.zip"))))


if __name__ == "__main__":
	main()
