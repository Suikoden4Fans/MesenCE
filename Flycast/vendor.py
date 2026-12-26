#!/usr/bin/env python3
"""Copies the parts of Flycast that the Dreamcast core uses, and applies this project's few changes (patches/).

  vendor.py check                  checks that src/ is the original source plus the patches, and nothing else
  vendor.py copy <Flycast folder>  copies the files again from a checkout (with its submodules), applies the patches, records the hashes
  vendor.py diff <Flycast folder>  writes patches/mesen.patch again, from the differences between the checkout and src/

The list of files is computed: the sources below, and every file of Flycast that they include (on any system), except the headers
that are in Interface/compat.
"""
import hashlib, os, re, shutil, subprocess, sys, tempfile, zipfile, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
TARGET = os.path.join(HERE, "src")
COMPAT = os.path.join(HERE, "Interface", "compat")
PATCH = os.path.join(HERE, "patches", "mesen.patch")
SUMS = os.path.join(HERE, "SHA256SUMS")
FONT = os.path.join(HERE, "Interface", "BiosFont.inc")

# Not used: arcade machines, network, menus, sound output, custom textures, translations, archives (Interface/ takes their place)
SOURCES = """
core/cheats core/emulator core/serialize core/stdclass
core/hw/aica/aica core/hw/aica/aica_if core/hw/aica/aica_mem core/hw/aica/dsp core/hw/aica/dsp_interp core/hw/aica/dsp_x64
core/hw/aica/sgc_if
core/hw/arm7/arm7 core/hw/arm7/arm7_rec core/hw/arm7/arm7_rec_x64 core/hw/arm7/arm_mem
core/hw/flashrom/at93cxx core/hw/flashrom/flashrom core/hw/flashrom/nvmem core/hw/flashrom/x76f100
core/hw/gdrom/gdrom_response core/hw/gdrom/gdromv3
core/hw/holly/holly_intc core/hw/holly/sb core/hw/holly/sb_mem
core/hw/maple/maple_cfg core/hw/maple/maple_devs core/hw/maple/maple_helper core/hw/maple/maple_if
core/hw/mem/addrspace core/hw/mem/mem_watch
core/hw/modem/modem core/hw/modem/v42 core/hw/modem/v42bis
core/hw/pvr/Renderer_if core/hw/pvr/elan core/hw/pvr/pvr core/hw/pvr/pvr_mem core/hw/pvr/pvr_regs core/hw/pvr/pvr_sb_regs
core/hw/pvr/spg core/hw/pvr/ta core/hw/pvr/ta_ctx core/hw/pvr/ta_util core/hw/pvr/ta_vtx
core/hw/sh4/sh4_core_regs core/hw/sh4/sh4_cycles core/hw/sh4/sh4_interrupts core/hw/sh4/sh4_mem core/hw/sh4/sh4_mmr
core/hw/sh4/sh4_opcode_list core/hw/sh4/sh4_rom core/hw/sh4/sh4_sched core/hw/sh4/storeq
core/hw/sh4/dyna/blockmanager core/hw/sh4/dyna/decoder core/hw/sh4/dyna/driver core/hw/sh4/dyna/shil core/hw/sh4/dyna/ssa
core/hw/sh4/interpr/sh4_fpu core/hw/sh4/interpr/sh4_interpreter core/hw/sh4/interpr/sh4_opcodes
core/hw/sh4/modules/bsc core/hw/sh4/modules/ccn core/hw/sh4/modules/cpg core/hw/sh4/modules/dmac core/hw/sh4/modules/fastmmu
core/hw/sh4/modules/intc core/hw/sh4/modules/mmu core/hw/sh4/modules/rtc core/hw/sh4/modules/serial core/hw/sh4/modules/tmu
core/hw/sh4/modules/ubc
core/imgread/ImgReader core/imgread/cdi core/imgread/chd core/imgread/common core/imgread/cue core/imgread/gdi core/imgread/isofs
core/input/maplelink
core/linux/context core/linux/posix_vmem core/linux/unwind_info
shell/libretro/vmu_xhair
core/rec-x64/rec_x64
core/reios/descrambl core/reios/gdrom_hle core/reios/reios core/reios/reios_elf
core/rend/TexCache core/rend/osd core/rend/sorter core/rend/texconv core/rend/transform_matrix core/rend/norend/norend
core/rend/dx11/dx11context core/rend/dx11/dx11_naomi2 core/rend/dx11/dx11_overlay core/rend/dx11/dx11_renderer core/rend/dx11/dx11_renderstate
core/rend/dx11/dx11_shaders core/rend/dx11/dx11_texture core/rend/dx11/dx11context_lr
core/rend/dx11/oit/dx11_oitrenderer core/rend/dx11/oit/dx11_oitshaders
core/rend/gles/gldraw core/rend/gles/gles core/rend/gles/gltex core/rend/gles/naomi2 core/rend/gles/postprocess core/rend/gles/quad
core/windows/unwind_info core/windows/win_vmem
core/wsi/context core/wsi/gl_context
core/deps/chdpsr/cdipsr core/deps/md5/md5 core/deps/nowide/src/cstdio
core/deps/libelf/src/elf.c core/deps/libelf/src/elf32.c core/deps/libelf/src/elf64.c
core/deps/xxHash/xxhash.c
""".split()
INCLUDE_FOLDERS = (
	"core", "core/deps", "core/deps/glm", "core/deps/glm/glm/..", "core/deps/libelf/include", "core/deps/nowide/include", "core/deps/xbyak",
	"core/deps/xxHash", "shell/libretro")
# Only used by Flycast's own menus and windows (without LIBRETRO)
SKIPPED_HEADERS = """
input/gamepad_device.h rend/gles/opengl_driver.h rend/dx11/dx11_driver.h dx11_driver.h sdl.h egl.h osx.h ui/gui.h ui/imgui_driver.h ui/vgamepad.h
""".split()
OTHER_FILES = """
LICENSE fonts/biosfont.cpp core/deps/glm/copying.txt core/deps/nowide/LICENSE core/deps/xbyak/COPYRIGHT core/deps/xxHash/LICENSE
""".split()

INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.MULTILINE)


def file_hash(data):
	return hashlib.sha256(data).hexdigest()


def read(path):
	with open(path, "rb") as f:
		return f.read()


def list_files(root):
	result = []
	for folder, _, names in os.walk(root):
		result += [os.path.relpath(os.path.join(folder, n), root).replace(os.sep, "/") for n in names if not n.endswith(".o")]
	return sorted(result)


def needed_files(root):
	pending = [f if "." in os.path.basename(f) else f + ".cpp" for f in SOURCES]
	needed = set()
	while pending:
		name = pending.pop()
		if name in needed:
			continue
		needed.add(name)
		text = read(os.path.join(root, name)).decode("latin-1")
		for quote, include in INCLUDE.findall(text):
			if include in SKIPPED_HEADERS:
				continue
			folders = ((os.path.dirname(name),) if quote == '"' else ()) + (None,) + INCLUDE_FOLDERS
			for folder in folders:
				if folder is None:
					if os.path.isfile(os.path.join(COMPAT, include)):
						break
					continue
				path = os.path.normpath(os.path.join(folder, include)).replace(os.sep, "/")
				if not path.startswith("..") and os.path.isfile(os.path.join(root, path)):
					pending.append(path)
					break
	return sorted(needed | set(OTHER_FILES))


def patched_files():
	"""Names of the files that the patch changes"""
	return re.findall(r"^\+\+\+ b/(\S+)", read(PATCH).decode(), re.MULTILINE) if os.path.isfile(PATCH) else []


def apply_patch(root, reverse=False):
	if patched_files():
		subprocess.run(["patch", "-p1", "-s", "--binary", "--no-backup-if-mismatch"] + (["-R"] if reverse else []) + ["-i", PATCH], cwd=root, check=True)


def check():
	with open(SUMS) as f:
		expected = dict(reversed(line.rstrip("\n").split("  ", 1)) for line in f if line.strip())
	files = list_files(TARGET)
	problems = [f"missing: {f}" for f in expected if f not in files]
	problems += [f"not from Flycast: {f}" for f in files if f not in expected]

	# The hashes are those of the original files: take this project's changes out of the changed ones first
	changed = [f for f in patched_files() if f in files]
	with tempfile.TemporaryDirectory() as temp:
		for name in changed:
			os.makedirs(os.path.dirname(os.path.join(temp, name)), exist_ok=True)
			shutil.copyfile(os.path.join(TARGET, name), os.path.join(temp, name))
		try:
			apply_patch(temp, reverse=True)
		except subprocess.CalledProcessError:
			problems.append("patches/mesen.patch isn't the difference between the original files and src/")
		for name in files:
			path = os.path.join(temp if name in changed else TARGET, name)
			if name in expected and file_hash(read(path)) != expected[name]:
				problems.append(f"modified: {name}")
	print("\n".join(problems) if problems else f"{len(files)} files: Flycast's, {len(changed)} of them with the changes of patches/mesen.patch")
	return 1 if problems else 0


def write_font(source):
	"""The characters of the built-in BIOS, as text for the C++ compiler"""
	with zipfile.ZipFile(os.path.join(source, "fonts/biosfont.bin.zip")) as archive:
		font = archive.read(archive.namelist()[0])
	packed = zlib.compress(font, 9)
	packed += bytes(-len(packed) % 4)
	text = ""
	for i in range(0, len(packed), 4):
		value = int.from_bytes(packed[i:i + 4], "big")
		text += "".join(chr(40 + value // 85 ** digit % 85) for digit in range(4, -1, -1))
	text = text.replace("\\", "}").replace("?", "~")
	with open(FONT, "w", newline="\n") as f:
		f.write(f'"{len(font)}",\n' + "".join(f'"{text[i:i + 120]}",\n' for i in range(0, len(text), 120)))


def copy(source):
	names = needed_files(source)
	shutil.rmtree(TARGET, ignore_errors=True)
	with open(SUMS, "w", newline="\n") as f:
		for name in names:
			os.makedirs(os.path.dirname(os.path.join(TARGET, name)), exist_ok=True)
			shutil.copyfile(os.path.join(source, name), os.path.join(TARGET, name))
			f.write(f"{file_hash(read(os.path.join(source, name)))}  {name}\n")
	apply_patch(TARGET)
	write_font(source)
	print(f"{len(names)} files copied. New or removed source files must be changed in Flycast.vcxproj, too.")
	return 0


def diff(source):
	result = b""
	for name in needed_files(source):
		if read(os.path.join(source, name)) != read(os.path.join(TARGET, name)):
			output = subprocess.run(["diff", "-u", "--label", "a/" + name, "--label", "b/" + name, os.path.join(source, name), os.path.join(TARGET, name)], capture_output=True)
			result += output.stdout
	os.makedirs(os.path.dirname(PATCH), exist_ok=True)
	with open(PATCH, "wb") as f:
		f.write(result)
	print(f"{len(patched_files())} changed files")
	return 0


if __name__ == "__main__":
	if len(sys.argv) == 2 and sys.argv[1] == "check":
		sys.exit(check())
	if len(sys.argv) == 3 and sys.argv[1] == "copy":
		sys.exit(copy(sys.argv[2]))
	if len(sys.argv) == 3 and sys.argv[1] == "diff":
		sys.exit(diff(sys.argv[2]))
	sys.exit(__doc__)
