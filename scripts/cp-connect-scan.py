# Every CarPlay connect in the archived HMI outputs: what followed it.
import sys, re, glob, hashlib, os
def t(s):
    h, m, r = s.split(":"); return int(h) * 3600 + int(m) * 60 + float(r)
seen = set(); rows = []
for f in sorted(glob.glob("work/stick-archive/2026-11-*/**/hmi-*.out", recursive=True) + glob.glob("work/stick-archive/2026-11-*/**/*hmi*.out", recursive=True)):
    data = open(f, errors="replace").read()
    h = hashlib.md5(data[:200000].encode()).hexdigest()
    if h in seen: continue
    seen.add(h)
    ev = []
    for line in data.split("\n"):
        m = re.match(r"(\d\d:\d\d:\d\d\.\d\d\d) (\w[\w-]*): (.*)", line)
        if m: ev.append((t(m.group(1)), m.group(2), m.group(3), m.group(1)))
    first_power = next((e[2] for e in ev if e[1] == "power" and e[2].startswith("car o")), "")
    for i, e in enumerate(ev):
        if e[1] != "carplay" or not e[2].startswith("connect("): continue
        t0 = e[0]; r = {"file": f.replace("work/stick-archive/", ""), "at": e[3], "res": e[2].split("->")[-1].strip(),
                        "boot": "off-first" if first_power.startswith("car off") else "on"}
        # what came before: seconds since the last car on, last disconnect
        prev_on = [x for x in ev[:i] if x[1] == "power" and x[2].startswith("car on")]
        prev_dis = [x for x in ev[:i] if x[1] == "carplay" and "connection state 4" in x[2]]
        r["since_on"] = round(t0 - prev_on[-1][0], 1) if prev_on else None
        r["since_end"] = round(t0 - prev_dis[-1][0], 1) if prev_dis else None
        for x in ev[i + 1:]:
            dt = round(x[0] - t0, 1)
            if x[1] == "carplay" and x[2].startswith("connect("): break
            if x[1] == "power" and x[2].startswith("car off"): r.setdefault("car_off", dt); break
            if x[1] == "carplay":
                if "connection state 2" in x[2]: r.setdefault("state2", dt)
                if "connection state 4" in x[2]: r.setdefault("state4", dt)
                if "main screen owner 1" in x[2]: r.setdefault("owner1", dt)
                if "main screen owner 2" in x[2]: r.setdefault("owner2", dt)
                if x[2] == "video status 1": r.setdefault("video1", dt)
                if x[2] == "video status 2": r.setdefault("video2", dt)
                if "setVideoActivationState" in x[2] and ",1," in x[2]: r.setdefault("approve", x[2].split("->")[-1].strip())
                if "stream" in x[2] and "starts" in x[2]: r.setdefault("audio", dt)
            if x[1] == "bluetooth" and "ConnectionStatus 1" in x[2]: r.setdefault("bt", dt)
        else:
            r["log_end"] = round(ev[-1][0] - t0, 1)
        rows.append(r)
cols = ["at", "boot", "since_on", "since_end", "res", "state2", "owner1", "video1", "approve", "video2", "owner2", "audio", "bt", "state4", "car_off", "log_end"]
print(" | ".join(cols) + " | file")
for r in rows:
    print(" | ".join(str(r.get(c, "-")) for c in cols) + " | " + r["file"])
