"""Exercise 15 independent participant sessions against the C++ server on TCP."""
import concurrent.futures
import base64
import http.client
import json
import shutil
import subprocess
import sys
import threading
import tempfile
from pathlib import Path
from urllib.parse import urlsplit, urlencode


class Phone:
    def __init__(self, url, cookie=""):
        self.room = urlsplit(url)
        conn = http.client.HTTPConnection(self.room.netloc, timeout=8)
        conn.request("GET", self.room.path, headers={"Cookie": cookie} if cookie else {})
        reply = conn.getresponse()
        assert reply.status == 200
        self.cookie = cookie or reply.getheader("Set-Cookie").split(";", 1)[0]
        page = reply.read().decode()
        assert "내 화면 설정" in page and "이름 확정" in page and "EventSource" in page
        conn.close()

    def call(self, route="state", **data):
        conn = http.client.HTTPConnection(self.room.netloc, timeout=8)
        headers = {"Cookie": self.cookie}
        if route == "state":
            conn.request("GET", self.room.path + route, headers=headers)
        else:
            headers.update({"Origin": "http://" + self.room.netloc,
                            "Content-Type": "application/x-www-form-urlencoded"})
            conn.request("POST", self.room.path + route, urlencode(data), headers)
        reply = conn.getresponse()
        value = json.loads(reply.read())
        conn.close()
        return reply.status, value

    def stream(self):
        conn = http.client.HTTPConnection(self.room.netloc, timeout=8)
        conn.request("GET", self.room.path + "events", headers={"Cookie": self.cookie})
        feed = conn.getresponse()
        assert feed.status == 200 and "text/event-stream" in feed.getheader("Content-Type")
        return conn, feed


def update(feed):
    while True:
        line = feed.readline()
        if not line:
            raise RuntimeError("Event stream ended")
        if line.startswith(b"data: "):
            return json.loads(line[6:])


def main():
    with tempfile.TemporaryDirectory() as temporary:
        run(Path(temporary))
        if len(sys.argv)>2:
            check_previous_registration(Path(sys.argv[2]), Path(temporary))


def check_previous_registration(source, temporary):
    path = temporary / "previous-room.odr"
    shutil.copyfile(source,path)
    with subprocess.Popen([sys.argv[1], str(path)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          encoding="utf-8", bufsize=1) as host:
        try:
            assert host.stdout.readline().startswith("http://127.0.0.1:")
            host.stdin.write("restore\n")
            host.stdin.flush()
            primary, new_url = host.stdout.readline().strip().split(" ")
            assert primary == "PRIMARY"
            entries = Phone(new_url).call()[1]
            assert entries["capacity"] == 12 and len(entries["horses"]) == 15
            assert all(h["status"] == "ready" and h["name"] for h in entries["horses"][:12])
            assert all(h["status"] == "free" for h in entries["horses"][12:])
            print("PASS previous Windows package's confirmed 12-team roster, names and three additional unclaimed types.")
        finally:
            host.stdin.write("exit\n")
            host.stdin.flush()


def run(temporary):
    state_file = temporary / "event.odr"
    # A two-pixel JPEG exercises the optional photo path without bundling an unrelated artwork.
    picture = base64.b64decode(
        "/9j/4AAQSkZJRgABAQEAYABgAAD/2wBDAAMCAgMCAgMDAwMEAwMEBQgFBQQEBQoHBwYIDAoMDAsKCwsNDhIQDQ4R"
        "DgsLEBYQERMUFRUVDA8XGBYUGBIUFRT/2wBDAQMEBAUEBQkFBQkUDQsNFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQU"
        "FBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBT/wAARCAACAAIDASIAAhEBAxEB/8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAw"
        "QFBgcICQoL/8QAtRAAAgEDAwIEAwUFBAQAAAF9AQIDAAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkKFh"
        "cYGRolJicoKSo0NTY3ODk6Q0RFRkdISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmqKjp"
        "KWmp6ipqrKztLW2t7i5usLDxMXGx8jJytLT1NXW19jZ2uHi4+Tl5ufo6erx8vP09fb3+Pn6/8QAHwEAAwEBAQEBAQEBA"
        "QAAAAAAAAECAwQFBgcICQoL/8QAtREAAgECBAQDBAcFBAQAAQJ3AAECAxEEBSExBhJBUQdhcRMiMoEIFEKRobHBCSMzUv"
        "AVYnLRChYkNOEl8RcYGRomJygpKjU2Nzg5OkNERUZHSElKU1RVVldYWVpjZGVmZ2hpanN0dXZ3eHl6goOEhYaHiImKkp"
        "OUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPExcbHyMnK0tPU1dbX2Nna4uPk5ebn6Onq8vP09fb3+Pn6/9oADAMBA"
        "AIRAxEAPwDyqiiivyI/Cj//2Q==")
    (temporary / "0.jpg").write_bytes(picture)
    with subprocess.Popen([sys.argv[1], str(state_file), str(temporary)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          encoding="utf-8", bufsize=1) as host:
        try:
            url = host.stdout.readline().strip()
            assert url.startswith("http://127.0.0.1:") and "/r/" in url, url
            def admin(cmd):
                host.stdin.write(cmd + "\n")
                host.stdin.flush()
                return host.stdout.readline().strip()

            with concurrent.futures.ThreadPoolExecutor(max_workers=15) as pool:
                phones = list(pool.map(lambda _: Phone(url), range(15)))
                assert len({p.cookie for p in phones}) == 15
                c, feed = phones[0].stream()
                initial = update(feed)
                assert len(initial["horses"]) == 15 and initial["capacity"] == 2
                assert initial["horses"][0]["portrait"] and not initial["horses"][1]["portrait"]
                image_conn = http.client.HTTPConnection(phones[0].room.netloc, timeout=8)
                image_conn.request("GET", phones[0].room.path + "portrait/0.jpg",
                                   headers={"Cookie": phones[0].cookie})
                image = image_conn.getresponse()
                assert image.status == 200 and image.getheader("Content-Type") == "image/jpeg" and image.read() == picture
                image_conn.close()
                barrier = threading.Barrier(15)
                def compete(i):
                    barrier.wait()
                    return phones[i].call("reserve", kind=0)[0]
                codes = list(pool.map(compete, range(15)))
                assert codes.count(200) == 1 and codes.count(409) == 14, codes
                winner = codes.index(200)
                assert update(feed)["horses"][0]["status"] == "held"
                assert admin("freeze") != "OK"
                assert phones[winner].call("confirm", name="   ")[0] == 409
                assert phones[winner].call("confirm", name="기말고사 탈출")[0] == 200
                assert update(feed)["horses"][0]["name"] == "기말고사 탈출"
                second = (winner + 1) % 15
                assert phones[second].call("reserve", kind=1)[0] == 200
                assert phones[second].call("confirm", name="마지막 종")[0] == 200
                spare = (winner + 2) % 15
                assert phones[spare].call("reserve", kind=2)[0] == 409
                assert admin("freeze") == "OK"
                assert phones[winner].call("release")[0] == 409
                assert phones[winner].call("confirm", name="수정 시도")[0] == 409
                assert admin("reopen") == "OK" and admin("over-capacity") != "OK" and admin("fifteen") == "OK"
                rest = [i for i in range(15) if i not in (winner, second)]
                def join(item):
                    kind, index = item
                    p = phones[index]
                    assert p.call("reserve", kind=kind)[0] == 200
                    assert p.call("confirm", name=f"달려라 {kind+1}번")[0] == 200
                list(pool.map(join, enumerate(rest, 2)))
                assert admin("two") != "OK"
                assert phones[second].call("reserve", kind=0)[0] == 409
                board = phones[second].call()[1]
                assert sum(h["mine"] for h in board["horses"]) == 1
                assert all(h["status"] == "ready" for h in board["horses"])
                assert board["horses"][1]["mine"]
                assert admin("freeze") == "OK"
                assert phones[winner].call()[1]["frozen"]
                assert admin("reopen") == "OK"
                p = phones[rest[-1]]
                assert p.call("release")[0] == 200
                assert admin("operator-claim") == "OK" and admin("operator-release") == "OK"
                assert p.call()[1]["horses"][-1]["status"] == "free"
                feed.close()
                c.close()
                assert p.call("reserve", kind=14)[0] == 200
                assert admin("save") == "OK"  # Fourteen confirmed and one pending.
                assert phones[winner].cookie.split("=", 1)[1].encode() not in state_file.read_bytes()
                assert p.call("confirm", name="눈꽃 막차")[0] == 200
                assert admin("save") == "OK"
                assert admin("freeze") == "OK"
                primary, new_url = admin("restore").split(" ")
                assert primary == "PRIMARY" and new_url != url
                phone = Phone(new_url, p.cookie)
                restored = phone.call()[1]
                assert not restored["frozen"] and restored["capacity"] == 15
                assert restored["horses"][14]["mine"] and restored["horses"][14]["name"] == "눈꽃 막차"
                assert all(e["status"] == "ready" for e in restored["horses"])
                state_file.write_bytes(b"incomplete saved game")
                backup, backup_url = admin("restore").split(" ")
                assert backup == "BACKUP" and new_url != backup_url
                restored = Phone(backup_url, phones[winner].cookie).call()[1]
                assert restored["horses"][0]["mine"] and restored["horses"][14]["status"] == "free"
                assert sum(e["status"] == "ready" for e in restored["horses"]) == 14
            print("PASS 15 TCP clients, 15 independent cookies, one winner from 15 simultaneous "
                  "claims, live SSE update, own naming, 2/15 seats, freeze/reopen, operator actions, "
                  "Windows-protected save/restore with rotated room, preserved ownership and backup recovery.")
        finally:
            host.stdin.write("exit\n")
            host.stdin.flush()


if __name__ == "__main__":
    main()
