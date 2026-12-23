#!/usr/bin/env python3
"""Build ME-Injector.apk (no Gradle/Android Studio required).

Needs:
  - Android SDK build-tools (aapt2, zipalign) and a platform android.jar
  - JDK (javac, java)
  - ../ondevice/me-device.zip (the verified on-device payload bundle)
  - ~/.android/debug.keystore (standard debug signing key)
"""
import hashlib
import os
import shutil
import subprocess
import sys
import zipfile

VERSION_NAME = "5.1.1"
VERSION_CODE = 511
MENU_VERSION = "5.1.1"
BUNDLE_URL = (
    "https://raw.githubusercontent.com/beans745/ME-universal/"
    "main/ondevice/me-device.zip"
)
PACKAGE = "dev.beans745.meinjector"

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
BUILD = os.path.join(HERE, "build")
DIST = os.path.join(HERE, "dist")


def die(msg):
    print("ERROR:", msg, file=sys.stderr)
    sys.exit(1)


def run(cmd, cwd=None):
    print(">", " ".join('"%s"' % c if " " in str(c) else str(c) for c in cmd))
    r = subprocess.run(cmd, cwd=cwd)
    if r.returncode != 0:
        die("command failed (%s): %s" % (r.returncode, cmd[0]))


def find_sdk():
    candidates = []
    for env in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        if os.environ.get(env):
            candidates.append(os.environ[env])
    local = os.environ.get("LOCALAPPDATA")
    if local:
        candidates.append(os.path.join(local, "Android", "Sdk"))
    candidates += [
        os.path.expanduser("~/Android/Sdk"),
    ]
    for c in candidates:
        if c and os.path.isdir(os.path.join(c, "build-tools")):
            return c
    die("Android SDK not found; set ANDROID_HOME")


def find_tool(sdk, name):
    for root in ("build-tools", "platform-tools"):
        base = os.path.join(sdk, root)
        if not os.path.isdir(base):
            continue
        for ver in sorted(os.listdir(base), reverse=True):
            for ext in ("", ".exe", ".bat"):
                p = os.path.join(base, ver, name + ext)
                if os.path.isfile(p):
                    return p
    die("tool not found: " + name)


def find_build_tools(sdk):
    base = os.path.join(sdk, "build-tools")
    vers = [v for v in os.listdir(base) if os.path.isdir(os.path.join(base, v))]
    if not vers:
        die("no build-tools installed")
    return os.path.join(base, sorted(vers)[-1])


def find_platform(sdk):
    base = os.path.join(sdk, "platforms")
    wanted = ["android-35", "android-34"]
    for w in wanted:
        jar = os.path.join(base, w, "android.jar")
        if os.path.isfile(jar):
            return jar
    vers = []
    if os.path.isdir(base):
        for v in os.listdir(base):
            jar = os.path.join(base, v, "android.jar")
            if os.path.isfile(jar):
                vers.append((v, jar))
    if not vers:
        die("no platforms/android-*/android.jar found")
    return sorted(vers)[-1][1]


def find_java_tool(name):
    home = os.environ.get("JAVA_HOME")
    if home:
        exe = os.path.join(home, "bin", name + (".exe" if os.name == "nt" else ""))
        if os.path.isfile(exe):
            return exe
    found = shutil.which(name)
    if found:
        return found
    die("%s not found; install a JDK and put it on PATH" % name)


def md5_file(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def read_me_sh_var(name):
    path = os.path.join(REPO, "ondevice", "me.sh")
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith(name + "="):
                return line.split("=", 1)[1].strip().strip('"')
    return ""


def main():
    if os.path.isdir(BUILD):
        shutil.rmtree(BUILD)
    os.makedirs(BUILD)
    os.makedirs(DIST, exist_ok=True)

    bundle = os.path.join(REPO, "ondevice", "me-device.zip")
    if not os.path.isfile(bundle):
        die("missing " + bundle)
    bundle_md5 = md5_file(bundle)
    script_version = read_me_sh_var("VERSION")
    lib_md5 = read_me_sh_var("LIB_MD5")
    frida_md5 = read_me_sh_var("FRIDA_MD5")
    if script_version != MENU_VERSION:
        die("menu version mismatch: build.py %s vs ondevice/me.sh %s" % (MENU_VERSION, script_version))
    if not lib_md5:
        die("could not read LIB_MD5 from ondevice/me.sh")
    if not frida_md5:
        die("could not read FRIDA_MD5 from ondevice/me.sh")
    lib_size = read_me_sh_var("LIB_SIZE")
    frida_size = read_me_sh_var("FRIDA_SIZE")
    if not lib_size.isdigit() or not frida_size.isdigit():
        die("could not read LIB_SIZE/FRIDA_SIZE from ondevice/me.sh")
    me_sh_path = os.path.join(REPO, "ondevice", "me.sh")
    with open(me_sh_path, "rb") as f:
        me_sh_bytes = f.read()
    with zipfile.ZipFile(bundle) as z:
        if "me.sh" not in z.namelist():
            die("bundle is missing me.sh")
        if z.read("me.sh") != me_sh_bytes:
            die("bundle me.sh is stale; rebuild ondevice/me-device.zip first")
        got_lib = hashlib.md5(z.read("libIIUniversalMenu.so")).hexdigest()
        got_frida = hashlib.md5(z.read("frida-inject")).hexdigest()
        if got_lib != lib_md5:
            die("bundle libIIUniversalMenu.so md5 mismatch (%s != %s)" % (got_lib, lib_md5))
        if got_frida != frida_md5:
            die("bundle frida-inject md5 mismatch (%s != %s)" % (got_frida, frida_md5))
    print("payload bundle:", bundle, os.path.getsize(bundle), "bytes md5", bundle_md5)
    print("payload library md5:", lib_md5, "frida md5:", frida_md5, "menu version", script_version)

    sdk = find_sdk()
    bt = find_build_tools(sdk)
    android_jar = find_platform(sdk)
    aapt2 = os.path.join(bt, "aapt2.exe" if os.name == "nt" else "aapt2")
    zipalign = os.path.join(bt, "zipalign.exe" if os.name == "nt" else "zipalign")
    d8_jar = os.path.join(bt, "lib", "d8.jar")
    apksigner_jar = os.path.join(bt, "lib", "apksigner.jar")
    for p in (aapt2, zipalign, d8_jar, apksigner_jar):
        if not os.path.isfile(p):
            die("missing build tool: " + p)
    javac = find_java_tool("javac")
    java = find_java_tool("java")

    keystore = os.path.join(os.path.expanduser("~"), ".android", "debug.keystore")
    if not os.path.isfile(keystore):
        os.makedirs(os.path.dirname(keystore), exist_ok=True)
        keytool = find_java_tool("keytool")
        run([
            keytool, "-genkeypair", "-v",
            "-keystore", keystore,
            "-storepass", "android",
            "-alias", "androiddebugkey",
            "-keypass", "android",
            "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
            "-dname", "CN=Android Debug,O=Android,C=US",
        ])

    assets = os.path.join(BUILD, "assets")
    os.makedirs(assets)
    shutil.copyfile(bundle, os.path.join(assets, "me-device.zip"))
    assert md5_file(os.path.join(assets, "me-device.zip")) == bundle_md5

    gensrc = os.path.join(BUILD, "gensrc", *PACKAGE.split("."))
    os.makedirs(gensrc)
    with open(os.path.join(gensrc, "BuildConfig.java"), "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "package %s;\n\n"
            "final class BuildConfig {\n"
            "    static final String BUNDLE_MD5 = \"%s\";\n"
            "    static final String BUNDLE_URL = \"%s\";\n"
            "    static final String MENU_VERSION = \"%s\";\n"
            "    static final String APP_VERSION = \"%s\";\n"
            "    static final String LIB_MD5 = \"%s\";\n"
            "    static final String FRIDA_MD5 = \"%s\";\n"
            "    static final long LIB_SIZE = %sL;\n"
            "    static final long FRIDA_SIZE = %sL;\n"
            "}\n" % (PACKAGE, bundle_md5, BUNDLE_URL, MENU_VERSION, VERSION_NAME, lib_md5, frida_md5, lib_size, frida_size)
        )

    gen = os.path.join(BUILD, "gen")
    os.makedirs(gen)
    compiled_res = os.path.join(BUILD, "res.zip")
    run([aapt2, "compile", "--dir", os.path.join(HERE, "res"), "-o", compiled_res])

    unsigned = os.path.join(BUILD, "unsigned.apk")
    run([
        aapt2, "link",
        "-o", unsigned,
        "-I", android_jar,
        "--manifest", os.path.join(HERE, "AndroidManifest.xml"),
        "-A", assets,
        "--java", gen,
        "--min-sdk-version", "29",
        "--target-sdk-version", "34",
        "--version-code", str(VERSION_CODE),
        "--version-name", VERSION_NAME,
        compiled_res,
    ])

    classes = os.path.join(BUILD, "classes")
    os.makedirs(classes)
    sources = []
    for root in (os.path.join(HERE, "src"), gensrc, gen):
        for dp, _, fn in os.walk(root):
            for name in fn:
                if name.endswith(".java"):
                    sources.append(os.path.join(dp, name))
    if not sources:
        die("no Java sources")
    run([
        javac,
        "-source", "8", "-target", "8", "-Xlint:-options",
        "-encoding", "UTF-8",
        "-classpath", android_jar,
        "-d", classes,
    ] + sources)

    class_files = []
    for dp, _, fn in os.walk(classes):
        for name in fn:
            if name.endswith(".class"):
                class_files.append(os.path.join(dp, name))
    dex_dir = os.path.join(BUILD, "dex")
    os.makedirs(dex_dir)
    run([
        java, "-cp", d8_jar, "com.android.tools.r8.D8",
        "--release", "--min-api", "29",
        "--lib", android_jar,
        "--output", dex_dir,
    ] + class_files)

    dex = os.path.join(dex_dir, "classes.dex")
    if not os.path.isfile(dex):
        die("d8 did not produce classes.dex")
    with zipfile.ZipFile(unsigned, "a", compression=zipfile.ZIP_DEFLATED) as z:
        z.write(dex, "classes.dex")

    aligned = os.path.join(BUILD, "aligned.apk")
    run([zipalign, "-f", "4", unsigned, aligned])

    out_apk = os.path.join(DIST, "ME-Injector.apk")
    if os.path.exists(out_apk):
        os.remove(out_apk)
    run([
        java, "-jar", apksigner_jar, "sign",
        "--ks", keystore,
        "--ks-key-alias", "androiddebugkey",
        "--ks-pass", "pass:android",
        "--key-pass", "pass:android",
        "--v1-signing-enabled", "false",
        "--v2-signing-enabled", "true",
        "--v3-signing-enabled", "true",
        "--out", out_apk,
        aligned,
    ])
    run([java, "-jar", apksigner_jar, "verify", "--verbose", out_apk])

    print()
    print("Built:", out_apk)
    print("Size :", os.path.getsize(out_apk), "bytes")
    print("MD5  :", md5_file(out_apk))
    h = hashlib.sha256()
    with open(out_apk, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    print("SHA256:", h.hexdigest())


if __name__ == "__main__":
    main()
