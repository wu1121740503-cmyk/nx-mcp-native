"""Behavior regressions for typed NX queries (no NX installation needed)."""
import json
from pathlib import Path
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "02_MCP_Server"))
import nx_query_tools as query


class Obj:
    def __init__(self, number, name="", **values):
        self.Tag, self.Name = number, name
        self.__dict__.update(values)


class Expression(Obj):
    Type = "Number"
    Equation = "length=12.5"
    RightHandSide = "12.5"
    Value = 12.5
    Units = None
    Status = "Valid"
    IsInterpartExpression = False
    IsUserLocked = False

    def GetOwningFeature(self):
        return None

    def GetExpressionParents(self):
        return getattr(self, "parents", [])

    def GetReferencingExpressions(self):
        return getattr(self, "children", [])

    def GetUsingFeatures(self):
        return getattr(self, "features", [])


class Feature(Obj):
    FeatureType, Timestamp, Suppressed = "EXTRUDE", 2, False

    def GetParents(self):
        return getattr(self, "parents", [])

    def GetChildren(self):
        return getattr(self, "children", [])

    def GetExpressions(self):
        return getattr(self, "expressions", [])

    def IsOutOfDate(self):
        return False

    def GetFeatureErrorCodesAndMessages(self):
        return getattr(self, "codes", []), self.GetFeatureErrorMessages()

    def GetFeatureErrorMessages(self):
        return getattr(self, "errors", [])

    def GetFeatureWarningMessages(self):
        return ["small edge"]

    def GetFeatureHintMessages(self):
        return []


class Component(Obj):
    IsComponentOrAncestorSuppressed, ReferenceSet = False, "MODEL"

    def GetChildren(self):
        return getattr(self, "children", [])

    def GetPosition(self):
        return types.SimpleNamespace(X=10, Y=20, Z=30), types.SimpleNamespace(
            Xx=1, Xy=0, Xz=0, Yx=0, Yy=1, Yz=0, Zx=0, Zy=0, Zz=1)


class QueryTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.output = Path(temporary.name) / "result.json"
        self.objects = {}
        nx = types.ModuleType("NXOpen")
        nx.Expression = Expression
        nx.Features = types.ModuleType("NXOpen.Features")
        nx.Features.Feature = Feature
        nx.Assemblies = types.ModuleType("NXOpen.Assemblies")
        nx.Assemblies.Component = Component
        nx.TaggedObjectManager = types.SimpleNamespace(GetTaggedObject=self.objects.get)
        replacement = patch.dict(sys.modules, {"NXOpen": nx, "NXOpen.Features": nx.Features, "NXOpen.Assemblies": nx.Assemblies})
        replacement.start()
        self.addCleanup(replacement.stop)
        layers = types.SimpleNamespace(WorkLayer=1, GetAllObjectsOnLayer=lambda n: [Obj(100)] if n == 4 else [],
                                       GetState=lambda n: "WorkLayer" if n == 1 else "Hidden")
        self.part = Obj(1, "fixture", FullPath="fixture.prt", PartUnits="Millimeters", Expressions=[], Features=[],
                        Layers=layers, ComponentAssembly=types.SimpleNamespace(RootComponent=None))

    def run_query(self, kind, **arguments):
        q = dict(arguments, kind=kind, available_fields=list(query.FIELDS[kind]))
        exec(compile(query._RUNTIME, "<shipped_query>", "exec"), {
            "workPart": self.part, "parameters": {"query": q, "output_file": str(self.output)}})
        return json.loads(self.output.read_text(encoding="utf-8"))

    def test_expressions_typed_values_projection_and_filtered_paging(self):
        self.part.Expressions = [Expression(n, "length%d" % n) for n in range(10, 15)]
        response = self.run_query("expressions", fields=["tag", "name", "value"], name_contains="LENGTH", offset=1, limit=2)
        self.assertEqual(response["data"]["items"], [
            {"tag": 11, "name": "length11", "value": 12.5}, {"tag": 12, "name": "length12", "value": 12.5}])
        self.assertEqual(response["meta"]["total"], 5)
        self.assertEqual(response["meta"]["next_offset"], 3)
        self.assertIs(response["meta"]["read_only"], True)

    def test_attribute_values_preserve_integer_boolean_and_array_index(self):
        def attr(kind, **value):
            return types.SimpleNamespace(Type=kind, Title=kind, Category="process", Unit=None, Array=False,
                ArrayElementIndex=0, Inherited=False, Locked=False, Unset=False, **value)
        self.part.GetUserAttributes = lambda: [attr("3", IntegerValue=4), attr("2", BooleanValue=True)]
        response = self.run_query("attributes")
        rows = response["data"]["items"]
        self.assertIs(type(rows[0]["value"]), int)
        self.assertIs(rows[1]["value"], True)
        self.assertIsNone(rows[0]["array_index"])

    def assembly(self):
        prototype = Obj(400, "bolt", FullPath="bolt.prt", IsFullyLoaded=True)
        leaves = [Component(n, "bolt%d" % n, DisplayName="bolt", Prototype=prototype) for n in (21, 22)]
        root = Component(20, "assy", DisplayName="assy", Prototype=self.part, children=leaves)
        self.part.IsFullyLoaded = True
        self.part.ComponentAssembly.RootComponent = root
        return root, leaves

    def test_assembly_absolute_coordinates_and_bom_occurrence_counts(self):
        self.assembly()
        response = self.run_query("assembly")
        self.assertEqual(response["data"]["items"][1]["position"], [10.0, 20.0, 30.0])
        self.assertEqual(response["data"]["items"][1]["parent_tag"], 20)
        self.assertEqual(response["meta"]["coordinate_system"], "work_part_absolute")
        bom = self.run_query("bom")["data"]["items"]
        self.assertEqual(len(bom), 1)
        self.assertEqual(bom[0]["occurrences"], 2)
        self.assertEqual(bom[0]["component_tags"], [21, 22])

    def test_assembly_depth_limit_reports_incomplete_traversal(self):
        self.assembly()
        response = self.run_query("assembly", max_depth=0)
        self.assertTrue(response["meta"]["truncated"])
        self.assertEqual(response["meta"]["total"], 1)

    def test_diagnostics_distinguishes_errors_from_warnings(self):
        self.part.Features = [Feature(31, "healthy"), Feature(32, "failed", errors=["self intersection"], codes=[99])]
        response = self.run_query("diagnostics", only_failed=True)
        self.assertEqual([r["tag"] for r in response["data"]["items"]], [32])
        self.assertIs(response["data"]["items"][0]["failed"], True)
        self.assertEqual(response["data"]["items"][0]["error_codes"], [99])

    def test_layers_include_work_layer_and_count_native_objects(self):
        response = self.run_query("layers", fields=["layer", "object_count", "is_work_layer"])
        self.assertEqual(response["data"]["items"], [
            {"layer": 1, "object_count": 0, "is_work_layer": True},
            {"layer": 4, "object_count": 1, "is_work_layer": False}])

    def test_dependency_graph_is_deduplicated_and_directional(self):
        first, second = Feature(31, "first"), Feature(32, "second")
        first.children, second.parents = [second], [first]
        exp = Expression(41, "distance", features=[second])
        second.expressions = [exp]
        self.part.Features, self.part.Expressions = [first, second], [exp]
        response = self.run_query("dependencies")
        edges = {(r["source_tag"], r["target_tag"], r["relation"]) for r in response["data"]["items"]}
        self.assertEqual(edges, {(31, 32, "feature_parent"), (41, 32, "expression_used_by_feature")})
        self.assertEqual(len(response["data"]["items"]), 2)

    def test_rejects_unsafe_fields_and_wrong_kind_arguments_before_dispatch(self):
        with patch.object(query.journals, "_execute") as execute:
            for args in ({"kind": "expressions", "fields": ["__class__"]},
                         {"kind": "attributes", "root_tag": 1},
                         {"kind": "layers", "limit": True},
                         {"kind": "diagnostics", "object_tags": [1, 1]},
                         {"kind": "expressions", "fields": ["tag", "tag"]}):
                self.assertFalse(query.call_query_tool("nx_query", args)["ok"], args)
            execute.assert_not_called()


if __name__ == "__main__":
    unittest.main()
