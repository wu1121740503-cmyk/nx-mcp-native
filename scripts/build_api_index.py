"""Build a versioned, atomically replaced FTS5 index from the packaged sources."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sqlite3
import sys
import time
import uuid

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
from nx_api_tools import tokens


def sections(path):
    lines = path.read_text(encoding="utf-8-sig").splitlines()
    title, start, content = path.stem, 1, []
    for number, line in enumerate(lines, 1):
        if line.startswith("#") and content:
            yield title, start, "\n".join(content)
            content, start = [], number
        if line.startswith("#"):
            title = line.lstrip("# ")
        content.append(line)
    if content:
        yield title, start, "\n".join(content)


def build(destination, api_data=None, uf_doc=None, patterns_only=False, source_version=None):
    started = time.perf_counter()
    if patterns_only and (api_data or uf_doc):
        raise ValueError("--patterns-only cannot be combined with --api-data or --uf-doc")
    source = Path(api_data).expanduser().resolve(strict=True) if api_data else ROOT / "api_data.js"
    manual = Path(uf_doc).expanduser().resolve(strict=True) if uf_doc else ROOT / "03_Reference/UF_API_参考手册.md"
    source = source if not patterns_only and source.is_file() else None
    manual = manual if not patterns_only and manual.is_file() else None
    coverage = "api+project" if source else "uf+project" if manual else "project-only"
    label = source_version or ("User-imported local API reference (version unspecified)" if source or manual else "Project patterns only; import local references for API signatures")
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_name(destination.name + "." + uuid.uuid4().hex + ".tmp")
    connection = sqlite3.connect(temporary)
    count = 0
    try:
        connection.executescript("""
            PRAGMA journal_mode=OFF;
            PRAGMA synchronous=OFF;
            CREATE TABLE metadata(key TEXT PRIMARY KEY,value TEXT);
            CREATE TABLE documents(id INTEGER PRIMARY KEY,kind TEXT,language TEXT,name TEXT COLLATE NOCASE,
                qualified_name TEXT COLLATE NOCASE,owner TEXT COLLATE NOCASE,signature TEXT,description TEXT,
                source TEXT,line INTEGER,payload TEXT);
            CREATE INDEX name_lookup ON documents(name);
            CREATE INDEX qualified_lookup ON documents(qualified_name);
            CREATE INDEX owner_lookup ON documents(owner,language,kind);
            CREATE VIRTUAL TABLE search USING fts5(title,body,content='',tokenize='unicode61');
        """)

        def add(kind, language, name, qualified, owner, signature, description, source, line=1, payload=None):
            nonlocal count
            count += 1
            connection.execute("INSERT INTO documents VALUES(?,?,?,?,?,?,?,?,?,?,?)",
                               (count, kind, language, name, qualified, owner, signature, description, source, line,
                                json.dumps(payload or {}, ensure_ascii=False)))
            connection.execute("INSERT INTO search(rowid,title,body) VALUES(?,?,?)",
                               (count, tokens(qualified + " " + name), tokens(signature + " " + description)))

        if source is not None:
            raw = source.read_text(encoding="utf-8-sig").strip()
            data = json.loads(raw[raw.index("=") + 1:].rstrip(";"))
            for function in data["C"]:
                name = function["n"]
                add("function", "uf", name, name, function.get("f", ""),
                    function.get("r", "") + " " + name + "(" + function.get("p", "") + ")",
                    function.get("d", ""), "api_data.js#C/" + name, payload=function)
            for cls in data["PY"]:
                module = cls.get("m", "NXOpen").replace(".__init__", "")
                qualified = module + "." + cls["c"]
                add("class", "python", cls["c"], qualified, module, qualified,
                    cls.get("d", ""), "api_data.js#PY/" + qualified,
                    payload={key: value for key, value in cls.items() if key != "ms"})
                for member in cls.get("ms", []):
                    name = member["n"]
                    add("member", "python", name, qualified + "." + name, qualified,
                        name + "(" + member.get("p", "") + ") -> " + member.get("r", ""),
                        member.get("d", ""), "api_data.js#PY/" + qualified + "/" + name, payload=member)
            for header in data["CPP"]:
                for cls in header.get("cs", []):
                    stem = Path(header["f"]).stem
                    namespace = stem.rsplit("_", 1)[0].replace("_", "::") + "::" if "_" in stem else ""
                    qualified = "NXOpen::" + namespace + cls["c"]
                    add("class", "cpp", cls["c"], qualified, namespace.rstrip(":"), qualified,
                        cls.get("d", ""), "api_data.js#CPP/" + header["f"])
                    for member in cls.get("ms", []):
                        name = member["n"]
                        add("member", "cpp", name, qualified + "::" + name, qualified,
                            member.get("r", "") + " " + name + "(" + member.get("p", "") + ")",
                            member.get("d", ""), "api_data.js#CPP/" + header["f"] + "/" + name, payload=member)
        documents = [manual] if manual is not None else []
        documents += sorted(path for path in (ROOT / "docs").glob("*.md") if path.name != "TOOLS.md")
        for path in documents:
            relative = "local-reference/uf-manual.md" if path == manual else path.relative_to(ROOT).as_posix()
            for title, line, text in sections(path):
                add("pattern", "uf" if path == manual else "project", title, title, path.stem,
                    "", text, relative, line)
        pattern_file = ROOT / "03_Reference" / "api_patterns.json"
        if pattern_file.exists():
            for pattern in json.loads(pattern_file.read_text(encoding="utf-8")):
                add("pattern", "project", pattern["name"], pattern["name"], "project patterns", "",
                    pattern["text"] + "\n" + " ".join(pattern.get("keywords", [])),
                    pattern.get("source", "03_Reference/api_patterns.json"), payload=pattern)
        metadata = {"version": "1", "source_version": label, "coverage": coverage,
                    "source_sha256": hashlib.sha256(source.read_bytes()).hexdigest() if source else "",
                    "uf_source_sha256": hashlib.sha256(manual.read_bytes()).hexdigest() if manual else "",
                    "documents": str(count)}
        connection.executemany("INSERT INTO metadata VALUES(?,?)", metadata.items())
        connection.execute("INSERT INTO search(search) VALUES('optimize')")
        connection.commit()
        connection.close()
        temporary.replace(destination)
    except BaseException:
        connection.close()
        temporary.unlink(missing_ok=True)
        raise
    print(json.dumps({"database": str(destination), "documents": count,
                      "size_bytes": destination.stat().st_size, "build_seconds": round(time.perf_counter() - started, 3)}, ensure_ascii=False))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, default=ROOT / "02_MCP_Server/data/nx_api.sqlite")
    parser.add_argument("--api-data", type=Path, help="Authorized local api_data.js; never downloaded")
    parser.add_argument("--uf-doc", type=Path, help="Authorized local UF manual in Markdown")
    parser.add_argument("--patterns-only", action="store_true", help="Index project documents and patterns only")
    parser.add_argument("--source-version", help="Version label shown in search responses; match imported references")
    options = parser.parse_args()
    build(options.output.resolve(), options.api_data, options.uf_doc, options.patterns_only, options.source_version)
