"""Check packaged search results and report measured FTS5 latency."""
import json
from pathlib import Path
import statistics
import sqlite3
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
from nx_api_tools import call_api_tool, DATABASE

CASES = [
    ("nx_api_search", {"query": "CreateBlock", "language": "python"}),
    ("nx_api_member", {"name": "NXOpen.Session.Execute", "language": "python"}),
    ("nx_api_member", {"name": "Execute", "owner": "NXOpen::Session", "language": "cpp"}),
    ("nx_api_pattern", {"query": "回滚"}),
    ("nx_api_pattern", {"query": "崩溃"}),
    ("nx_uf_doc", {"query": "UF_MODL_ask_face_props"}),
    ("nx_api_search", {"query": "孔中心"}),
    ("nx_api_search", {"query": "minimum distance"}),
    ("nx_api_search", {"query": "the method"}),
    ("nx_api_search", {"query": "get the"}),
    ("nx_api_search", {"query": "create a new"}),
    ("nx_api_member", {"name": "NXOpen.Session", "language": "python", "member_limit": 5}),
]


def verify():
    with sqlite3.connect(DATABASE) as connection:
        metadata = dict(connection.execute("SELECT key,value FROM metadata"))
    coverage = metadata.get("coverage", "api+project")
    cases = CASES if coverage == "api+project" else [
        ("nx_api_pattern", {"query": "回滚"}),
        ("nx_api_pattern", {"query": "装配"}),
        ("nx_api_pattern", {"query": "螺纹孔"})]
    timings = []
    for repeat in range(5):
        for name, arguments in cases:
            started = time.perf_counter()
            response = call_api_tool(name, arguments)
            elapsed = (time.perf_counter() - started) * 1000
            assert response["ok"], response
            assert response["result"]["count"] > 0, (name, arguments)
            assert all(item["source"] for item in response["result"]["results"])
            timings.append(elapsed)
    invalid = call_api_tool("nx_api_search", {"query": "***"})
    assert not invalid["ok"]
    result = {"coverage": coverage, "signature_checks": "included" if coverage == "api+project" else "not run; import local API references", "queries": len(timings), "median_ms": round(statistics.median(timings), 3),
              "p95_ms": round(sorted(timings)[int(len(timings) * 0.95) - 1], 3),
              "max_ms": round(max(timings), 3), "below_100ms": all(value < 100 for value in timings)}
    print(json.dumps(result))
    return result


if __name__ == "__main__":
    verify()
