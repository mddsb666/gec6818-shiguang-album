"""在 Windows 端使用 pyserial 和开发板的 rx 工具安装拾光相册。"""
import argparse
import binascii
import hashlib
import io
import re
import secrets
import tarfile
import time
from pathlib import Path

import serial
from serial.tools.list_ports import comports

ROOT = Path(__file__).resolve().parent
DEST = "/home/project/sg_76"
PROGRAM = ROOT / "light_arm"


def prompt(port, timeout=8):
    end = time.monotonic() + timeout
    data = b""
    while time.monotonic() < end:
        data += port.read(4096)
        if re.search(rb"root@GEC6818[^\r\n]*#\s*$", data):
            return data.decode("utf8", "replace").replace("\r", "")
    raise RuntimeError("没有收到 GEC6818 命令提示符 " + repr(data[-240:]))


def command(port, line, timeout=8):
    # 用独立标记判断命令返回值，避免把串口回显当作执行结果。
    mark = secrets.token_hex(3)
    port.write((line + "; echo " + mark + "-$?\r").encode())
    result = prompt(port, timeout)
    if mark + "-0" not in result:
        raise RuntimeError(result)
    return result


def transfer(port, data, name):
    def wait(options):
        end = time.monotonic() + 12
        while time.monotonic() < end:
            c = port.read()
            if c and c in options:
                return c
        raise TimeoutError("串口接收超时")

    port.write(("rx " + name + ".rx\r").encode())
    crc = wait(b"C\x15") == b"C"
    for pos in range(0, len(data), 128):
        # Xmodem 按 128 字节分块，序号循环，最后一块填充后在板上裁掉尾部。
        seq = (pos // 128 + 1) % 256
        block = data[pos:pos+128].ljust(128, b"\x1a")
        check = binascii.crc_hqx(block, 0).to_bytes(2, "big") if crc else bytes([sum(block) % 256])
        packet = bytes([1, seq, 255-seq]) + block + check
        for _ in range(8):
            port.write(packet)
            answer = wait(b"\x06\x15\x18")
            if answer == b"\x06":
                break
            if answer == b"\x18":
                raise RuntimeError("板端取消接收")
        else:
            raise RuntimeError("重试次数已用尽")
        if pos % 65536 == 0:
            print("已发送", pos, "/", len(data), flush=True)
    port.write(b"\x04")
    if wait(b"\x06\x15") == b"\x15":
        port.write(b"\x04")
        wait(b"\x06")
    prompt(port)
    result = command(port, f"head -c {len(data)} {name}.rx > {name}.tgz && md5sum {name}.tgz")
    if hashlib.md5(data).hexdigest() not in result:
        raise RuntimeError("压缩包传输校验失败")


def install(port):
    port.write(b"\r")
    print(prompt(port))
    command(port, f"mkdir -p {DEST} && cd {DEST} && test -c /dev/fb0 && test -c /dev/input/event0")
    stage = "sg" + secrets.token_hex(3)
    command(port, f"mkdir {stage} && mkdir {stage}/photos")
    # 同名且内容相同的照片直接在板上复制，用户自行添加的其他文件不受影响。
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:gz", format=tarfile.USTAR_FORMAT) as archive:
        archive.add(PROGRAM, "light_arm")
        for i in range(1, 10):
            f = f"photos/{i}.bmp"
            checksum = hashlib.md5((ROOT / f).read_bytes()).hexdigest()
            if checksum in command(port, f"md5sum {f} 2>/dev/null || true"):
                command(port, f"cp {f} {stage}/{f}")
            else:
                archive.add(ROOT / f, f)
    transfer(port, buf.getvalue(), stage)
    command(port, f"tar xzf {stage}.tgz -C {stage} && chmod +x {stage}/light_arm")
    print(command(port, f"(cd {stage} && ./light_arm --test >test.log && tail -1 test.log)", 30))
    # 仅在新程序通过测试后，替换本项目的执行文件，保留上一版备份和旧配置。
    command(port, "mkdir -p photos && if test -f light_arm; then cp -p light_arm light_arm.previous; fi")
    # 文件替换后旧进程的 exe 路径可能改变。先按完整路径查找并停止旧实例，防止两个程序争用屏幕。
    command(port, f'for i in $(pidof light_arm); do if [ "$(readlink /proc/$i/exe)" = "{DEST}/light_arm" ]; then kill -TERM $i; fi; done')
    command(port, f'sleep 1; busy=0; for i in $(pidof light_arm); do if [ "$(readlink /proc/$i/exe)" = "{DEST}/light_arm" ]; then busy=1; fi; done; test "$busy" = 0')
    command(port, f"cp {stage}/photos/*.bmp photos/ && mv {stage}/light_arm light_arm")
    command(port, "sleep 1; ./light_arm </dev/null >v2.log 2>&1 & echo $! >v2.pid")
    print(command(port, "sleep 2; cat v2.log; kill -0 $(cat v2.pid) && head -c 1536000 /dev/fb0 | md5sum"))
    command(port, f"rm -f {stage}.rx {stage}.tgz {stage}/*.raw {stage}/photos/*.bmp {stage}/test.log")
    command(port, f"rmdir {stage}/photos {stage}")
    print("部署成功，程序已在后台运行")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="上传并启动拾光相册 2.0")
    parser.add_argument("--port", help="例如 COM3，默认检测唯一的 CH340")
    args = parser.parse_args()
    choices = [p.device for p in comports() if p.vid == 0x1a86 and p.pid == 0x7523]
    if not args.port and len(choices) != 1:
        parser.error("请确认 CH340 已连接，或用 --port 指定串口")
    with serial.Serial(args.port or choices[0], 115200, timeout=.15, write_timeout=3) as port:
        install(port)
