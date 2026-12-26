# GitHub v2.3.0 update guide

This material prepares an update to an existing GitHub repository and its Release. It does not push to or modify a remote repository automatically. The suggested tag is `v2.3.0`; the suggested Release title is **NX MCP v2.3.0: controlled code execution, precise queries and native refinement tools**.

## What goes where

| Material | Destination |
| --- | --- |
| Repository overlay | Merge the prepared source directory into the existing working copy; preserve `.git`, `LICENSE`, contribution history and other project-specific files |
| Release notes | Use `RELEASE_NOTES_v2.3.0.md` or `RELEASE_NOTES_v2.3.0.en.md` as the Release body; when pasting, adapt repository document links to the actual repository at tag `v2.3.0` |
| Two version-specific packages | Upload as Release assets; use each only with the matching NX file version |
| Source archive | Optional Release asset; GitHub's automatically generated Source code archive reflects only the files committed at the selected tag |
| Sanitized evidence archive | Upload as a Release asset so readers can inspect scenarios, timing scope and reproduction results |
| SHA-256 list | Upload with the assets for integrity checks |

## Update the existing repository

1. Open the working copy of the previously published repository. Verify its root and current branch. Save or commit current work, then create an update branch such as `release/v2.3.0`.
2. Merge the prepared repository overlay into the root. Preserve `.git` and the existing history. Keep the existing license, author and contribution notices.
3. Review the changes. Source handlers, six JSON definitions, tool catalogs, current guides and Chinese client rules must belong to the same version. Remove obsolete files only after reviewing the specific change, rather than emptying the repository first.
4. Run offline checks and the builds/regressions needed for the target SDK. A successful `tools/list` or compilation does not establish modeling correctness. Keep public MCP and native golden results separate.
5. Before committing, inspect `git diff`, `git diff --check` and `git status --short`. The publication material excludes local references, the complete derived API database and runtime state; do not add them back while merging. The included project-only index derives from project documents and FAQs.
6. Commit and use the repository's normal review/merge/push process. Pushing and publishing are subsequent actions for the maintainer; this package contains no automatic push or credentials.

The following checks operate on your own working copy:

```powershell
git status --short
git switch -c release/v2.3.0
# After merging the prepared repository overlay:
git diff --stat
git diff --check
git status --short
python -B .\scripts\check_runtime.py
python -B .\scripts\check_queries.py
python -B .\scripts\check_execution.py
python -B .\scripts\check_journal.py
python -B .\scripts\check_mcp.py
```

If the update branch already exists, switch to it instead of creating it again. The scripts use the Python standard library. Complete API retrieval checks require the local reference import described below.

## Local API/UF references and indexing

Public packages exclude the local `api_data.js`, UF reference manual and complete database derived from those sources. They include a project-only index containing project documents and FAQs, allowing `nx_api_pattern` to search modeling patterns immediately. Signature, member and UF documentation content for `nx_api_search`, `nx_api_member` and `nx_uf_doc` requires the user's own authorized local references.

From the project root, run the following commands after replacing the example paths with your own reference files:

```powershell
python -B .\scripts\build_api_index.py --api-data 'X:\private\api_data.js' --uf-doc 'X:\private\UF.md' --source-version 'NX2512 local authorized references'
python -B .\scripts\check_api_search.py
```

The default output is `02_MCP_Server/data/nx_api.sqlite`. Deploy it as `data/nx_api.sqlite` in the actual runtime directory and check its state with `nx_doctor`. To regenerate only the public project pattern index:

```powershell
python -B .\scripts\build_api_index.py --patterns-only
```

The importer accepts its supported API snapshot structure; it does not automatically parse arbitrary HTML/PDF documents or inspect the target SDK. Confirm version-specific signatures against the installed SDK. A project pattern index does not replace an API signature library. Do not upload a complete local database as though it were the public project-only index. The reported 60 retrieval timings used the complete local 241,859-record index and are not a new measurement of the public project index.

## Field unfolding thickness dependency

Every field unfolding run in `NxUnfoldBtn` calls `MeasureSharedThickness`, which obtains thickness through `UnfoldThickness.Measure` in a separate `NXStripLayout.dll`. That field module is not included in the five-DLL public package. Point `NX_UNFOLD_MEASUREMENT_DLL` to an existing module; the legacy default location is `D:\LAYOUT\STARTUP\NXStripLayout.dll`. A missing module produces error 8 with the default `allow_default_thick=0`.

The reported native unfolding case used this existing field dependency. A clean-machine acceptance test has not been performed. Keep this prerequisite in the publication notes; packaging five DLLs does not establish fully standalone unfolding. Retain real thickness measurement rather than bypassing a missing module with a default thickness. See [distribution and dependency notes](docs/PUBLIC_DISTRIBUTION.en.md).

## Create the GitHub Release

1. Create tag `v2.3.0` at the intended commit containing the merged changes. If that tag exists, inspect its target instead of overwriting a historical release.
2. Create a Release in GitHub, select the tag, enter the title and paste the appropriate release notes.
3. Upload `nx-mcp-v2.3.0-nx2512.1700-win-x64.zip`, `nx-mcp-v2.3.0-nx2612.1700-win-x64.zip`, `nx-mcp-v2.3.0-source.zip`, `nx-mcp-v2.3.0-evidence.zip` and `SHA256SUMS.txt`.
4. Preview attachment names, versions and document links. Preserve the separate claims of **39/39 public NX2512 stdio cases** and **34/34 native cases per version, including 29/29 modeling cases**. Do not describe these as all 155 tools having passed live acceptance.
5. After publishing, download an asset, verify it against the SHA-256 list, then reproduce connection, queries and disposable-part validation in a test environment.

## Installation guidance for users

Save work, exit NX/MCP and back up the existing runtime and startup bridge. Select the package matching the `ugraf.exe` file version. Deploy five matching DLLs, the Python modules and six definitions together. Preserve user extensions, audits, logs and existing `unfold.ini`. Merge the client configuration and fill in local interpreter, server and NX root paths. Reconnect, call `nx_status` and `nx_doctor`, then validate with a test part. Repository documents: [modeling SOP](docs/建模SOP.md), [Chinese client rules](mcp_agent_config/README_中文.md) and [complete upgrade report](docs/UPGRADE_2.3.zh-CN.md).

