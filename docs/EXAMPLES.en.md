# Verify a complete modeling request

[Home](../README.en.md) · [中文](EXAMPLES.zh-CN.md) · [Tool arguments](TOOLS.md) · [JSON sequence](../examples/surface.json)

## First surface

Create a disposable millimeter part named `surface_demo.prt` in NX. Give the following prompt to the local MCP client.

> Check nx_status and stop if the work part differs from surface_demo.prt. Record the initial body count with nx_bodies. Use nx_point to create A(0,0,0), B(40,0,0), C(40,30,6) and D(0,30,0) in boundary order. Record the returned tags. Use nx_four_point_surface to create TEST_PATCH. Fit the view, run nx_body_check and nx_geometry_properties on the new sheet, and report its tag, area and fault count. Wait for review before saving.

Point C sits 6 mm above the XY plane. Expect one additional sheet and four reusable input points. The requests below use unique names. If names collide, pass current-session tags as strings.

| Step | Tool | Arguments |
|---|---|---|
| 1 | `nx_status` | `{}` |
| 2 | `nx_bodies` | `{}` |
| 3 | `nx_point` | `{"x":0,"y":0,"z":0,"name":"A"}` |
| 4 | `nx_point` | `{"x":40,"y":0,"z":0,"name":"B"}` |
| 5 | `nx_point` | `{"x":40,"y":30,"z":6,"name":"C"}` |
| 6 | `nx_point` | `{"x":0,"y":30,"z":0,"name":"D"}` |
| 7 | `nx_four_point_surface` | `{"points":"A,B,C,D","name":"TEST_PATCH"}` |
| 8 | `nx_body_check` | `{"body":"TEST_PATCH","check_intersections":true}` |
| 9 | `nx_geometry_properties` | `{"object":"TEST_PATCH"}` |

## Pick a surface operation

| Available geometry | Tool and arguments | Check |
|---|---|---|
| Four corners | `nx_four_point_surface` · `{"points":"A,B,C,D"}` | Supply points in perimeter order. |
| One section and guide | `nx_styled_sweep` · `{"section":"SEC","guide":"PATH","body_preference":"sheet"}` | Use an open profile for a sheet and a closed profile for a solid. |
| Two or more sections | `nx_studio_surface` · `{"sections":"S1,S2","guides":"G1,G2"}` | Optional guides should intersect every section. |
| Two sets of crossing curves | `nx_curve_mesh` · `{"primary":"U1,U2,U3","cross":"V1,V2,V3"}` | Supply at least two curves per family. Check intersection tolerance, order and direction. |

`nx_styled_sweep` uses a fixed-direction single-section UF sweep. `orientation=arc_length` selects arc-length alignment. Other compatibility values use parameter alignment. The single-section implementation accepts `transition` for compatibility. Look up enum values and types in [tools.json](tools.json).

## Check a known dimension

> In a fresh millimeter test part, create two lines with nx_line. Use SEC from (0,0,0) to (10,0,0) and PATH from (0,0,0) to (0,0,20). Sweep SEC along PATH with nx_styled_sweep to produce a sheet called PLANE_A. Use nx_geometry_properties and nx_body_check to verify one face and an area close to 200 mm². On failure, report the tool name, inputs and NX error.

Requesting `body_preference=solid` on this open line should produce a closed-section error. Check the body count afterward. A closed circular profile with a 5 mm radius swept 20 mm along its normal has an expected volume of about 1,570.8 mm³.

## Client messages

The [JSON sequence](../examples/surface.json) contains ordered call arguments. Confirm the scratch part before creating objects, run calls sequentially, and check MCP `isError` plus the structured envelope's `ok`. Read model results under `data` and consult `error.hint` on failure. A stdio client sends `initialize`, reads its modeling `instructions`, then sends `notifications/initialized`, followed by `tools/list` and `tools/call`. Use one JSON message per line and read replies only for requests with IDs. See the [stdio checker](../scripts/check_mcp.py).

## Example for forming work

> Report the current work part and units. List solids and sheets. Measure the thickness of the selected body and explain where the measurement came from using geometry properties and minimum distance. List the surfaces, direction, thickness and licenses needed for forming. Wait for review before offsetting or unfolding.

Confirm input sheet, thickness, surface convention and fixed region before one-step analysis. `nx_onestep` cleans up its input sheet. Use a disposable copy. After a timeout, check the NX feature tree and session before retrying.

