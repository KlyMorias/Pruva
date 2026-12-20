"""Exercise concurrent GETs, cancellation, slot reuse and connection loss.
No external sites or NICs. Server responses are released out of order.
"""
from pathlib import Path
import os
import sys
import tempfile
import threading

from interact import Desk
from machine import WORK
from net import Site, make_certs, serve, trusted_test_image


PAGES = [
    (f"<title>Sekme {i}</title><p>" + "gün " * (i + 1) + "</p>" + " " * 64).encode()
    for i in range(9)
]


class Gate(Site):
    def do_GET(self):
        self.close_connection = True
        self.server.paths.append(self.path)
        if self.path not in [f"/{i}" for i in range(len(PAGES))]:
            self.send_error(404)
            return
        index = int(self.path[1:])
        data = PAGES[index]
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.server.arrived[index].set()
        try:
            # Send a byte periodically to distinguish a waiting server from
            # a dead connection even under slow firmware emulation.
            for offset in range(40):
                if self.server.release[index].wait(1):
                    self.wfile.write(data[offset:])
                    return
                self.wfile.write(data[offset:offset + 1])
                self.wfile.flush()
        except OSError:
            pass  # The guest explicitly closed the tab or lost the link.


def exercise(folder, tls):
    scheme = "https" if tls else "http"
    image = None
    if tls:
        make_certs(folder)
        image = trusted_test_image(folder)
    opts = ["-netdev", "user,id=ns",
            "-device", os.getenv("NIC", "e1000") + ",netdev=ns,id=lan"]
    with serve(folder if tls else None, Gate) as srv, Desk(
        "channels-" + scheme, net=True, image=image, extra=opts
    ) as v:
        srv.arrived = [threading.Event() for _ in PAGES]
        srv.release = [threading.Event() for _ in PAGES]

        def request(index, new=False):
            if new:
                v.key("ctrl-t", .3)
            v.key("ctrl-l", .25)
            v.text(f"{scheme}://10.0.2.2:{srv.server_port}/{index}\n", .081)
            assert srv.arrived[index].wait(8), (index, srv.paths, v.read()[-650:])

        def finish(index):
            mark = len(v.read())
            srv.release[index].set()
            v.wait(f"{scheme.upper()} 200 / {len(PAGES[index])} bytes", 10, mark)
            v.wait("Reader:", 7, mark)

        v.ready()
        v.wait("Network: DHCP ", 15)
        v.key("ret", .48)
        v.launch("pus")
        for n in range(6):
            request(n, n != 0)
        assert "Reader:" not in v.read()
        v.clean_shot("pending")
        v.key("ctrl-3", .32)
        v.key("ctrl-w", .38)
        request(6, True)
        srv.release[2].set()
        for n in (4, 1, 6, 3, 5, 0):
            finish(n)
        v.clean_shot("complete")
        assert v.read().count("Reader:") == 6
        assert srv.paths == [f"/{i}" for i in range(7)], srv.paths

        request(7)
        v.key("ctrl-1", .33)
        request(8)
        mark = len(v.read())
        v.call("set_link", name="lan", up=False)
        v.wait("Ağ bağlantısı kesildi", 12, mark)
        v.key("alt-f4", .36)
        assert v.read()[mark:].count("Ağ bağlantısı kesildi") == 2, v.read()[-700:]
        for gate in srv.release:
            gate.set()
        assert "PANIC" not in v.read()
        assert srv.paths == [f"/{i}" for i in range(9)], srv.paths
        print("PASS", scheme, "six active channels, close, reuse, out-of-order, link loss", flush=True)


if __name__ == "__main__":
    WORK.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as folder:
        exercise(Path(folder), "--trusted" in sys.argv)
