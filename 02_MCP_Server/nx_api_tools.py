"""Indexed local NX API, UF documentation and project patterns."""
import json
import os
from pathlib import Path
import re
import sqlite3
import time

BASE = Path(__file__).resolve().parent
DATABASE = Path(os.environ.get("NX_MCP_API_DB", str(BASE / "data" / "nx_api.sqlite")))


def tokens(text):
    text = re.sub(r"([a-z0-9])([A-Z])", r"\1 \2", text)
    words = re.findall(r"[a-zA-Z0-9]+|[\u3400-\u9fff]+", text.lower())
    result = []
    for word in words:
        if "\u3400" <= word[0] <= "\u9fff":
            result.extend(word)
            result.extend(word[index:index + 2] for index in range(len(word) - 1))
        else:
            result.append(word)
    return " ".join(result)


COMMON = {"query": {"type": "string", "minLength": 1, "maxLength": 500},
          "limit": {"type": "integer", "minimum": 1, "maximum": 30, "default": 8}}


def definition(name, description, properties, required):
    return {"name": name, "description": description, "inputSchema": {
        "type": "object", "properties": properties, "required": required, "additionalProperties": False}}


TOOLS = [
    definition("nx_api_search", "通过本地 SQLite FTS5 搜索 NXOpen Python/C++ 与 UF API，返回签名摘要和来源。支持英文标识符、中文关键词及前缀。",
               {**COMMON, "language": {"type": "string", "enum": ["all", "python", "cpp", "uf"], "default": "all"}}, ["query"]),
    definition("nx_api_member", "读取本地 API 类或成员的完整签名、参数和文档。name 可用完整限定名或短名称，owner 可限定所属类，重载逐条返回。",
               {"name": {"type": "string", "minLength": 1, "maxLength": 500},
                "owner": {"type": "string", "maxLength": 500},
                "language": {"type": "string", "enum": ["all", "python", "cpp", "uf"], "default": "all"},
                "limit": COMMON["limit"],
                "member_offset": {"type": "integer", "minimum": 0, "default": 0},
                "member_limit": {"type": "integer", "minimum": 1, "maximum": 100, "default": 30}}, ["name"]),
    definition("nx_api_pattern", "检索项目常见问题、实测 API 陷阱与使用模式，返回本地文档来源和行号。资料保留原有版本与历史验证背景。", COMMON, ["query"]),
    definition("nx_uf_doc", "检索 UF C API 完整签名、参数方向与说明，同时搜索 UF 参考手册。可传函数名或关键词。", COMMON, ["query"]),
]
DEFINITIONS = {tool["name"]: tool for tool in TOOLS}


def _validate(name, arguments):
    from nx_process_tools import _validate as validate
    validate(arguments, DEFINITIONS[name]["inputSchema"])


def call_api_tool(name, arguments):
    started = time.perf_counter()
    try:
        _validate(name, arguments)
        if not DATABASE.is_file():
            raise FileNotFoundError("Build the local API index with scripts/build_api_index.py")
        connection = sqlite3.connect(DATABASE.as_uri() + "?mode=ro", uri=True, timeout=1)
        connection.row_factory = sqlite3.Row
        try:
            limit = arguments.get("limit", 8)
            language = arguments.get("language", "all")
            filters, values = [], []
            if name == "nx_api_pattern":
                filters.append("d.kind='pattern'")
            elif name == "nx_uf_doc":
                filters.append("d.language='uf'")
            else:
                filters.append("d.kind IN ('class','member','function')")
            if language != "all":
                filters.append("d.language=?")
                values.append(language)
            exact = arguments.get("name", arguments.get("query", "")).strip()
            if not tokens(exact):
                raise ValueError("Search requires a name, word or Chinese keyword")
            if name == "nx_api_member":
                filters.append("(d.qualified_name=? COLLATE NOCASE OR d.name=? COLLATE NOCASE)")
                values.extend((exact, exact))
                if arguments.get("owner"):
                    filters.append("(d.owner=? COLLATE NOCASE OR d.owner LIKE ? ESCAPE '\\')")
                    owner = arguments["owner"]
                    escaped = owner.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_")
                    values.extend((owner, "%" + escaped))
                rows = connection.execute("SELECT d.* FROM documents d WHERE " + " AND ".join(filters) + " ORDER BY d.id LIMIT ?", values + [limit]).fetchall()
            else:
                translations = {"孔中心": "hole center", "孔": "hole", "圆柱": "cylinder", "平面": "plane",
                                "坐标": "point coordinates", "法向": "normal", "曲线": "curve", "曲面": "surface",
                                "拉伸": "extrude", "倒圆": "blend", "回滚": "undo", "保存": "save", "草图": "sketch"}
                expanded = translations.get(exact, exact) if name == "nx_api_search" else exact
                words = list(dict.fromkeys(tokens(expanded).split()))[:24]
                stopwords = {"a", "an", "the", "of", "for", "to", "in", "on", "at", "by", "with", "from", "is", "are", "be", "this", "that", "self"}
                words = [word for word in words if word not in stopwords] or words
                # CJK bigrams carry phrase specificity without requiring ICU.
                bigrams = [word for word in words if len(word) == 2 and "\u3400" <= word[0] <= "\u9fff"]
                if bigrams:
                    words = [word for word in words if not (len(word) == 1 and "\u3400" <= word[0] <= "\u9fff")]
                match = " AND ".join('"' + word + '"*' for word in words)
                sql = ("WITH candidates AS MATERIALIZED (SELECT d.*, bm25(search,8.0,1.0) AS rank "
                       "FROM search JOIN documents d ON d.id=search.rowid WHERE search MATCH ? AND "
                       + " AND ".join(filters) + " LIMIT 4000) SELECT * FROM candidates ORDER BY rank LIMIT ?")
                rows = []
                if re.fullmatch(r"[a-zA-Z_][a-zA-Z0-9_:.]*", exact):
                    escaped = exact.replace("_", "\\_")
                    rows = connection.execute("SELECT d.* FROM documents d WHERE " + " AND ".join(filters)
                                              + " AND (d.name LIKE ? ESCAPE '\\' OR d.qualified_name=? COLLATE NOCASE) "
                                              "ORDER BY CASE WHEN d.name=? COLLATE NOCASE THEN 0 ELSE 1 END,d.kind,d.id LIMIT ?",
                                              values + [escaped + "%", exact, exact, limit]).fetchall()
                if not rows:
                    rows = connection.execute(sql, [match] + values + [limit]).fetchall()
            results = []
            for row in rows:
                item = {key: row[key] for key in ("id", "kind", "language", "name", "qualified_name", "owner", "signature", "source", "line")}
                item["description"] = row["description"] if name in ("nx_api_member", "nx_uf_doc", "nx_api_pattern") else row["description"][:900]
                if name == "nx_api_member" or name == "nx_uf_doc":
                    item["details"] = json.loads(row["payload"])
                if name == "nx_api_member" and row["kind"] == "class":
                    item["member_count"] = connection.execute("SELECT count(*) FROM documents WHERE owner=? AND language=? AND kind='member'",
                                                              (row["qualified_name"], row["language"])).fetchone()[0]
                    members = connection.execute("SELECT name,qualified_name,signature FROM documents WHERE owner=? AND language=? AND kind='member' ORDER BY id LIMIT ? OFFSET ?",
                                                 (row["qualified_name"], row["language"], arguments.get("member_limit", 30), arguments.get("member_offset", 0)))
                    item["members"] = [dict(member) for member in members]
                results.append(item)
            metadata = dict(connection.execute("SELECT key,value FROM metadata"))
            return {"ok": True, "result": {"results": results, "count": len(results),
                    "elapsed_ms": round((time.perf_counter() - started) * 1000, 3),
                    "fts_candidate_limit": 4000,
                    "index_version": metadata.get("version"), "source_version": metadata.get("source_version"),
                    "database": str(DATABASE)}}
        finally:
            connection.close()
    except (OSError, ValueError, TypeError, KeyError, sqlite3.Error) as error:
        return {"ok": False, "error": {"code": "NX_API_SEARCH_ERROR", "message": str(error), "retryable": False}}
