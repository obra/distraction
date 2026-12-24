"""Pick a relay from the selected Edition peer and the current tailnet map."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from edition_peer import relay

peer = dict(HostName="news", Relay="xyz")
mapping = {"Regions": {"3": {"RegionCode": "abc", "RegionID": 3},
                       "19": {"RegionCode": "xyz", "RegionID": 19}}}
assert relay([peer], "news", mapping) == 19
for peers in ([], [peer, peer], [dict(peer, Relay="")], [dict(peer, Relay="unknown")]):
    try:
        relay(peers, "news", mapping)
    except ValueError:
        continue
    raise AssertionError("Unresolved Edition node or relay")
