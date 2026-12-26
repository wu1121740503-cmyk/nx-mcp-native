"""Fixed, read-only NXOpen queries with typed rows, field projection and paging.

This module never accepts source code, expressions to evaluate, or method names.
The shipped implementation alone runs in NX's main thread through ProcessJournal.
"""
import json
from pathlib import Path
import time
import uuid

import nx_journal_tools as journals
from nx_process_tools import _validate

KINDS = ("expressions", "attributes", "assembly", "bom", "diagnostics", "layers", "dependencies")
FIELDS = {
    "expressions": ("tag", "name", "type", "equation", "right_hand_side", "value", "units", "status", "is_interpart", "is_user_locked", "owner_feature_tag", "read_errors"),
    "attributes": ("object_tag", "object_name", "title", "category", "type", "value", "array_index", "units", "inherited", "locked", "unset", "read_errors"),
    "assembly": ("tag", "name", "display_name", "parent_tag", "depth", "path", "prototype_tag", "prototype_path", "loaded", "suppressed", "reference_set", "child_count", "position", "orientation", "read_errors"),
    "bom": ("prototype_path", "prototype_tag", "name", "reference_set", "occurrences", "component_tags", "loaded", "suppressed_occurrences", "read_errors"),
    "diagnostics": ("tag", "name", "feature_type", "timestamp", "suppressed", "out_of_date", "error_codes", "errors", "warnings", "hints", "failed", "read_errors"),
    "layers": ("layer", "state", "is_work_layer", "object_count", "object_tags", "read_errors"),
    "dependencies": ("source_tag", "source_name", "target_tag", "target_name", "relation", "external_part", "read_errors"),
}

TOOL = {
    "name": "nx_query",
    "description": "通用只读精确查询：expressions 表达式、attributes 属性、assembly 装配树、bom 按原型和引用集汇总的出现次数、diagnostics 特征失败诊断、layers 图层、dependencies 特征与表达式直接依赖。全部返回 JSON 原生类型；offset/limit 分页，fields 白名单字段投影，name_contains 不区分大小写过滤。坐标采用工作部件单位；装配 position/orientation 为工作装配绝对变换，嵌套组件已包含祖先变换。不会自动加载组件、更新或保存模型。示例 {kind:'expressions',fields:['tag','name','value'],limit:50}；反例：不能把 fields 当代码执行。BOM occurrences 是结构出现次数，不冒充 Teamcenter/物料实数数量。",
    "annotations": {"title": "NX 通用只读查询", "readOnlyHint": True, "destructiveHint": False, "idempotentHint": True, "openWorldHint": False},
    "inputSchema": {"type": "object", "additionalProperties": False, "required": ["kind"], "properties": {
        "kind": {"type": "string", "enum": list(KINDS), "description": "查询类别。assembly 返回带 parent_tag/depth 的平面树，bom 返回按原型与引用集分组的结构数量。"},
        "offset": {"type": "integer", "minimum": 0, "default": 0, "description": "从过滤后的第几行开始，零起始；模型变化时重新从零分页。"},
        "limit": {"type": "integer", "minimum": 1, "maximum": 500, "default": 50, "description": "每页行数，1–500。先取小页，再使用 meta.next_offset。"},
        "fields": {"type": "array", "items": {"type": "string", "minLength": 1}, "minItems": 1, "maxItems": 32, "description": "仅返回指定顶层字段；省略为全部。各类别可用字段见错误提示或返回 meta.available_fields。未知字段报错。"},
        "name_contains": {"type": "string", "maxLength": 500, "description": "对 name/title、BOM 原型名或依赖两端名称做不区分大小写的子串过滤。"},
        "object_tags": {"type": "array", "items": {"type": "integer", "minimum": 1}, "minItems": 1, "maxItems": 1024, "description": "可选真实对象 tag。attributes 默认为工作部件属性；expressions/diagnostics/dependencies 用来限定目标。不得传名称或拼接键。"},
        "root_tag": {"type": "integer", "minimum": 1, "description": "assembly/bom 可选组件根 tag；默认工作部件装配根。仅独立部件时返回空树。"},
        "max_depth": {"type": "integer", "minimum": 0, "maximum": 100, "default": 30, "description": "assembly/bom 最多遍历的父子层数，根为 0；达到深度时 meta.truncated=true。"},
        "include_suppressed": {"type": "boolean", "default": False, "description": "assembly/bom 是否包含组件或祖先已被抑制的出现；默认跳过。"},
        "leaf_only": {"type": "boolean", "default": False, "description": "assembly/bom 仅保留没有子组件的叶子；默认也显示子装配。"},
        "only_failed": {"type": "boolean", "default": False, "description": "diagnostics 仅保留有错误的特征；警告、抑制和过期状态本身不等同失败。"},
        "include_empty": {"type": "boolean", "default": False, "description": "layers 是否返回空图层；默认仅含对象图层和工作图层。"},
        "direction": {"type": "string", "enum": ["parents", "children", "both"], "default": "both", "description": "dependencies 的直接依赖方向；parent→child，expression→using feature。不会加载外部部件。"},
        "wait": {"type": "integer", "minimum": 1, "maximum": 300, "default": 30, "description": "最多等待 NX 主线程响应的秒数；超时后按 meta.run_id 查询 nx_journal_result，不要立即重复。"},
    }},
}
TOOLS = [TOOL]
DEFINITIONS = {TOOL["name"]: TOOL}

# The source is a constant. All caller values enter only the JSON parameters map.
_RUNTIME = r'''
import json
import math
from pathlib import Path
import NXOpen
import NXOpen.Assemblies
import NXOpen.Features

def nx_query_main(q):
    part = workPart
    if part is None:
        raise RuntimeError("当前没有工作部件，请先打开部件")
    kind = q['kind']
    fields = q['available_fields']
    selected = q.get('fields', fields)
    name_filter = q.get('name_contains', '').casefold()
    read_errors = []
    errors_dropped = 0
    max_errors = 100

    def read(obj, name, fallback=None, method=False, arguments=()):
        nonlocal errors_dropped
        try:
            value = getattr(obj, name)
            return value(*arguments) if method else value
        except Exception as error:
            if len(read_errors) < max_errors:
                read_errors.append({'tag': int(getattr(obj, 'Tag', 0)), 'member': name, 'message': str(error)})
            else:
                errors_dropped += 1
            return fallback

    def tag(obj):
        return (int(obj.Tag) or None) if obj is not None else None

    def text(value):
        return None if value is None else str(value)

    def enum(value, labels=None):
        if value is None:
            return None
        token = str(value).split('.')[-1]
        if token.lstrip('-').isdigit():
            number = int(token)
            return labels.get(number, number) if labels else number
        return token

    def finite(value):
        if isinstance(value, float) and not math.isfinite(value):
            return None
        return value

    def xyz(value):
        return None if value is None else [finite(float(value.X)), finite(float(value.Y)), finite(float(value.Z))]

    def json_value(value):
        if value is None or isinstance(value, (bool, int, float, str)):
            return finite(value)
        if isinstance(value, (list, tuple)):
            return [json_value(item) for item in value]
        if all(hasattr(value, member) for member in ('X', 'Y', 'Z')):
            return xyz(value)
        if hasattr(value, 'Tag'):
            return {'tag': tag(value), 'name': obj_name(value)}
        return str(value)

    def obj_name(obj):
        name = text(read(obj, 'Name', ''))
        if not name and isinstance(obj, NXOpen.Features.Feature):
            return text(read(obj, 'GetFeatureName', '', method=True))
        return name

    def object_by_tag(number):
        obj = NXOpen.TaggedObjectManager.GetTaggedObject(number)
        if obj is None:
            raise ValueError('对象 tag 不存在: %s' % number)
        return obj

    def targets(default):
        return [object_by_tag(number) for number in q['object_tags']] if q.get('object_tags') else default

    def attach_errors(row, start):
        if len(read_errors) > start:
            row['read_errors'] = read_errors[start:]
        return row

    rows = []
    truncated = False
    if kind == 'expressions':
        for exp in targets(part.Expressions):
            if not isinstance(exp, NXOpen.Expression):
                raise ValueError('expressions 的 object_tags 必须为表达式 tag')
            start = len(read_errors)
            etype = str(exp.Type)
            lower = etype.casefold()
            if lower == 'string':
                value = read(exp, 'StringValue')
            elif lower == 'integer':
                value = read(exp, 'IntegerValue')
            elif lower == 'boolean':
                value = read(exp, 'BooleanValue')
            elif lower in ('point', 'vector'):
                value = xyz(read(exp, 'PointValue' if lower == 'point' else 'VectorValue'))
            elif lower == 'list':
                value = json_value(read(exp, 'GetListValue', method=True))
            else:
                value = finite(read(exp, 'Value'))
            unit = read(exp, 'Units')
            owner = read(exp, 'GetOwningFeature', method=True)
            rows.append(attach_errors({'tag': tag(exp), 'name': obj_name(exp), 'type': etype,
                'equation': text(read(exp, 'Equation')), 'right_hand_side': text(read(exp, 'RightHandSide')),
                'value': value, 'units': text(read(unit, 'Abbreviation')) if tag(unit) else None,
                'status': enum(read(exp, 'Status'), {0:'OutOfDate',1:'UpToDate',2:'Locked',3:'Delayed',4:'Broken',5:'Unknown'}), 'is_interpart': bool(read(exp, 'IsInterpartExpression', False)),
                'is_user_locked': bool(read(exp, 'IsUserLocked', False)), 'owner_feature_tag': tag(owner)}, start))
    elif kind == 'attributes':
        for obj in targets([part]):
            attrs = obj.GetUserAttributes()
            for attr in attrs:
                start = len(read_errors)
                atype = enum(attr.Type, {0:'Invalid',1:'Null',2:'Boolean',3:'Integer',4:'Real',5:'String',6:'Time',7:'Reference',100:'Any'})
                lower = str(atype).casefold()
                if lower == 'integer':
                    value = int(attr.IntegerValue)
                elif lower == 'real':
                    value = finite(float(attr.RealValue))
                elif lower == 'boolean':
                    value = bool(attr.BooleanValue)
                elif lower == 'time':
                    value = str(attr.TimeValue)
                elif lower in ('string', 'reference'):
                    value = str(attr.StringValue)
                else:
                    value = None
                unit = attr.Unit
                rows.append(attach_errors({'object_tag': tag(obj), 'object_name': obj_name(obj),
                    'title': str(attr.Title), 'category': str(attr.Category), 'type': atype, 'value': value,
                    'array_index': int(attr.ArrayElementIndex) if attr.Array else None,
                    'units': text(read(unit, 'Abbreviation')) if lower == 'real' and tag(unit) else None,
                    'inherited': bool(attr.Inherited), 'locked': bool(attr.Locked), 'unset': bool(attr.Unset)}, start))
    elif kind in ('assembly', 'bom'):
        root = object_by_tag(q['root_tag']) if q.get('root_tag') else part.ComponentAssembly.RootComponent
        if root is not None and not isinstance(root, NXOpen.Assemblies.Component):
            raise ValueError('root_tag 必须为组件 tag')
        if root is not None:
            # Iterative pre-order avoids Python recursion limits on deep assemblies.
            stack, seen = [(root, None, 0, [])], set()
            while stack:
                comp, parent_tag, depth, parent_path = stack.pop()
                ctag = tag(comp)
                if ctag in seen:
                    raise RuntimeError('装配结构检测到重复组件 tag/循环: %s' % ctag)
                seen.add(ctag)
                start = len(read_errors)
                suppressed = bool(read(comp, 'IsComponentOrAncestorSuppressed', False))
                if suppressed and not q.get('include_suppressed', False):
                    continue
                name = obj_name(comp)
                path = parent_path + [name or str(ctag)]
                children = comp.GetChildren()
                proto = read(comp, 'Prototype')
                loaded = tag(proto) is not None and bool(read(proto, 'IsFullyLoaded', False))
                row = {'tag': ctag, 'name': name, 'display_name': text(read(comp, 'DisplayName', name)),
                    'parent_tag': parent_tag, 'depth': depth, 'path': path, 'prototype_tag': tag(proto),
                    'prototype_path': text(read(proto, 'FullPath')) if proto else None, 'loaded': loaded,
                    'suppressed': suppressed, 'reference_set': text(read(comp, 'ReferenceSet')),
                    'child_count': len(children)}
                if kind == 'assembly' and any(x in selected for x in ('position', 'orientation')):
                    transform = read(comp, 'GetPosition', method=True)
                    if transform:
                        origin, orient = transform
                        row['position'] = xyz(origin)
                        row['orientation'] = [[float(orient.Xx),float(orient.Xy),float(orient.Xz)],
                                              [float(orient.Yx),float(orient.Yy),float(orient.Yz)],
                                              [float(orient.Zx),float(orient.Zy),float(orient.Zz)]]
                    else:
                        row['position'] = row['orientation'] = None
                if not q.get('leaf_only', False) or not children:
                    rows.append(attach_errors(row, start))
                if depth < q.get('max_depth', 30):
                    stack.extend((child, ctag, depth + 1, path) for child in reversed(children))
                elif children:
                    truncated = True
        if kind == 'bom':
            groups = {}
            # The assembly root is the context, not a purchasable occurrence.
            for row in rows:
                if row['parent_tag'] is None:
                    continue
                key = (row['prototype_path'] or ('tag:' + str(row['prototype_tag'])) if row['prototype_tag'] else row['display_name'], row['reference_set'])
                if key not in groups:
                    groups[key] = {'prototype_path': row['prototype_path'], 'prototype_tag': row['prototype_tag'],
                        'name': row['display_name'], 'reference_set': row['reference_set'], 'occurrences': 0,
                        'component_tags': [], 'loaded': row['loaded'], 'suppressed_occurrences': 0}
                entry = groups[key]
                entry['occurrences'] += 1
                entry['component_tags'].append(row['tag'])
                entry['suppressed_occurrences'] += int(row['suppressed'])
                entry['loaded'] = entry['loaded'] and row['loaded']
                if row.get('read_errors'):
                    entry.setdefault('read_errors', []).extend(row['read_errors'])
            rows = list(groups.values())
    elif kind == 'diagnostics':
        for feature in targets(part.Features):
            if not isinstance(feature, NXOpen.Features.Feature):
                raise ValueError('diagnostics 的 object_tags 必须为特征 tag')
            start = len(read_errors)
            errors = list(read(feature, 'GetFeatureErrorMessages', [], method=True))
            codes = read(feature, 'GetFeatureErrorCodesAndMessages', ([], []), method=True)[0]
            row = {'tag': tag(feature), 'name': obj_name(feature) or text(read(feature, 'GetFeatureName', '', method=True)),
                'feature_type': text(read(feature, 'FeatureType')), 'timestamp': int(read(feature, 'Timestamp', 0)),
                'suppressed': bool(read(feature, 'Suppressed', False)),
                'out_of_date': bool(read(feature, 'IsOutOfDate', False, method=True)),
                'error_codes': [int(code) for code in codes], 'errors': [str(e) for e in errors],
                'warnings': [str(e) for e in read(feature, 'GetFeatureWarningMessages', [], method=True)],
                'hints': [str(e) for e in read(feature, 'GetFeatureHintMessages', [], method=True)],
                'failed': bool(errors or codes)}
            if not q.get('only_failed', False) or row['failed']:
                rows.append(attach_errors(row, start))
    elif kind == 'layers':
        work_layer = int(part.Layers.WorkLayer)
        for number in range(1, 257):
            objects = part.Layers.GetAllObjectsOnLayer(number)
            if not objects and not q.get('include_empty', False) and number != work_layer:
                continue
            row = {'layer': number, 'state': enum(part.Layers.GetState(number), {0:'WorkLayer',1:'Selectable',2:'Visible',3:'Hidden'}),
                'is_work_layer': number == work_layer, 'object_count': len(objects)}
            if 'object_tags' in selected:
                row['object_tags'] = [tag(obj) for obj in objects]
            rows.append(row)
    elif kind == 'dependencies':
        direction, seen_edges = q.get('direction', 'both'), set()
        def edge(source, target, relation, external_part=None):
            key = (tag(source), tag(target), relation, external_part)
            if key not in seen_edges:
                seen_edges.add(key)
                rows.append({'source_tag': tag(source), 'source_name': obj_name(source) if source else None,
                    'target_tag': tag(target), 'target_name': obj_name(target) if target else None,
                    'relation': relation, 'external_part': external_part})
        objects = targets(list(part.Features) + list(part.Expressions))
        for obj in objects:
            if isinstance(obj, NXOpen.Features.Feature):
                if direction in ('parents', 'both'):
                    for parent in obj.GetParents():
                        edge(parent, obj, 'feature_parent')
                    for exp in obj.GetExpressions():
                        edge(exp, obj, 'expression_used_by_feature')
                if direction in ('children', 'both'):
                    for child in obj.GetChildren():
                        edge(obj, child, 'feature_parent')
            elif isinstance(obj, NXOpen.Expression):
                if direction in ('parents', 'both'):
                    for parent in obj.GetExpressionParents():
                        edge(parent, obj, 'expression_parent')
                    if obj.IsInterpartExpression:
                        external, expression = obj.GetInterpartExpressionNames()
                        edge(None, obj, 'interpart_expression', str(external))
                        rows[-1]['source_name'] = str(expression)
                if direction in ('children', 'both'):
                    for child in obj.GetReferencingExpressions():
                        edge(obj, child, 'expression_parent')
                    for feature in obj.GetUsingFeatures():
                        edge(obj, feature, 'expression_used_by_feature')
            else:
                raise ValueError('dependencies 的 object_tags 必须为特征或表达式 tag')

    def matches(row):
        if not name_filter:
            return True
        values = [row.get(name, '') for name in ('name', 'title', 'object_name', 'display_name', 'source_name', 'target_name', 'prototype_path')]
        if kind == 'layers':
            values.append(row['layer'])
        return any(name_filter in str(value).casefold() for value in values if value is not None)

    rows = [row for row in rows if matches(row)]
    total = len(rows)
    offset, limit = q.get('offset', 0), q.get('limit', 50)
    page = [{field: row[field] for field in selected if field in row} for row in rows[offset:offset + limit]]
    end = offset + len(page)
    return {'ok': True, 'data': {'items': page}, 'meta': {'kind': kind, 'total': total,
        'offset': offset, 'limit': limit, 'returned': len(page), 'next_offset': end if end < total else None,
        'has_more': end < total, 'truncated': truncated, 'available_fields': fields,
        'work_part_tag': tag(part), 'work_part_path': part.FullPath or None,
        'part_units': enum(part.PartUnits, {0:'Inches',1:'Millimeters',2:'Mix',3:'Meters',4:'Micrometers'}), 'coordinate_system': 'work_part_absolute' if kind == 'assembly' else None,
        'read_only': True, 'warnings': read_errors, 'warnings_dropped': errors_dropped,
        'bom_quantity_semantics': 'structural_occurrences' if kind == 'bom' else None}, 'error': None}

result = nx_query_main(parameters['query'])
Path(parameters['output_file']).write_text(json.dumps(result, ensure_ascii=False, allow_nan=False), encoding='utf-8')
'''


def call_query_tool(name, arguments=None):
    """Run only the shipped fixed query, returning the standard MCP data envelope."""
    if arguments is None and isinstance(name, dict):
        arguments, name = name, "nx_query"
    started = time.perf_counter()
    result_path = None
    try:
        _validate(arguments, DEFINITIONS[name]["inputSchema"])
        kind = arguments["kind"]
        selected = arguments.get("fields", [])
        unknown = set(selected) - set(FIELDS[kind])
        if unknown:
            raise ValueError("%s 不支持字段 %s；可用字段：%s" % (kind, ", ".join(sorted(unknown)), ", ".join(FIELDS[kind])))
        if len(selected) != len(set(selected)):
            raise ValueError("fields 不能包含重复字段")
        if arguments.get("object_tags") and len(arguments["object_tags"]) != len(set(arguments["object_tags"])):
            raise ValueError("object_tags 不能包含重复 tag")
        specific = {"object_tags": {"expressions", "attributes", "diagnostics", "dependencies"},
                    "root_tag": {"assembly", "bom"}, "max_depth": {"assembly", "bom"},
                    "include_suppressed": {"assembly", "bom"}, "leaf_only": {"assembly", "bom"},
                    "only_failed": {"diagnostics"}, "include_empty": {"layers"}, "direction": {"dependencies"}}
        for key, kinds in specific.items():
            if key in arguments and kind not in kinds:
                raise ValueError("%s 仅适用于 %s" % (key, "/".join(sorted(kinds))))
        query = dict(arguments, available_fields=list(FIELDS[kind]))
        directory = Path(journals.RUNS) / "queries"
        directory.mkdir(parents=True, exist_ok=True)
        result_path = directory / (uuid.uuid4().hex + ".json")
        response = journals._execute({"code": _RUNTIME, "parameters": {"query": query, "output_file": str(result_path)},
            "name": "MCP readonly query: " + kind, "undo_mark": False, "rollback_on_error": False,
            "update": False, "wait": arguments.get("wait", 30), "output_limit": 0})
        journal_result = response.get("result", response.get("error", {}))
        if not response.get("ok"):
            bridge_error = journal_result.get("bridge_error", {})
            return {"ok": False, "data": None, "meta": {"kind": kind, "run_id": journal_result.get("run_id"),
                "elapsed_ms": round((time.perf_counter() - started) * 1000, 3)},
                "error": {"code": bridge_error.get("code", "NX_QUERY_FAILED"),
                    "message": journal_result.get("error", bridge_error.get("message", "NX 查询失败")),
                    "hint": "检查目标 tag 和工作部件。超时后先用 nx_journal_result 查询 meta.run_id，再决定是否重试。",
                    "retryable": False}}
        result = json.loads(result_path.read_text(encoding="utf-8"))
        result["meta"].update(elapsed_ms=round((time.perf_counter() - started) * 1000, 3), run_id=journal_result.get("run_id"))
        return result
    except (KeyError, OSError, ValueError, TypeError) as error:
        return {"ok": False, "data": None, "meta": {"elapsed_ms": round((time.perf_counter() - started) * 1000, 3)},
                "error": {"code": "NX_QUERY_ARGUMENT_ERROR", "message": str(error),
                          "hint": "使用 kind 对应的 fields 白名单和 JSON 原生数字 tag；limit 为 1–500。", "retryable": False}}
    finally:
        # Pending NX work may still write after timeout; leave its unique target path.
        if result_path is not None and result_path.exists():
            result_path.unlink(missing_ok=True)
