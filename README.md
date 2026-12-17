[![Total alerts](https://img.shields.io/lgtm/alerts/g/Azure/sonic-linkmgrd.svg?logo=lgtm&logoWidth=18)](https://lgtm.com/projects/g/Azure/sonic-linkmgrd/alerts/)

# Project


This repo tracks the source code of linkmgrd for dual-ToR topology.

# IPv6 Probing

- IPv4 remains preferred. Active-active ports use `soc_ipv6` only when
    `soc_ipv4` is absent. The shared endpoint selection also allows active-standby
    ports to use `server_ipv6` when `server_ipv4` is absent. IPv6 receive and
    switch-command unit tests cover active-standby; live validation is scoped to
    active-active ports.
- Configure non-unspecified Loopback2 and Loopback3 addresses in the selected
    family before creating probers. Missing selected-family loopbacks raise a
    configuration exception with an ERROR log before GUID generation, socket
    initialization, or hardware session creation.
- Restart linkmgrd after changing the selected address family, including
    removing `soc_ipv4` to select IPv6. Existing probers do not rebuild their
    socket filters, GUIDs, and hardware sessions for a family change. Correct
    incomplete loopback configuration before restarting linkmgrd as well.
- Normal probing intervals are family-specific. The decreased interval used
    to measure switchover overhead is intentionally shared by IPv4 and IPv6
    (10 ms by default), despite the legacy IPv4 name of its accessor.

# Coding style guide

Please follow the simple rules laid out below (will update as needed):

## Spacing
- Please configure your editor to enable expand white spaces. Do not use tab for spacing in source code.

- Please configure your editor to set tab stop at 4 spaces. And use 4 white spaces for each indentation level.

- Please leave one white space after following keywords:

```
    if (...)

    while (...)

    for (...)
```

## Curly braces
- Function definition: start a new line
```
void function(...)
{
    // code block
}
```

- if/for/while condition when condition is one liner: same line
```
if (...) {
    // code block
}
```

- if/for/while condition expands multiple lines: start a new line with ending ')' and '{'
```
if (...
    ...
) {
    // code block
}
```

## Indentations
- Please use 4 white spaces for each indentation level.

- Multiple line condition indentation for (if/while/for) and/or function calls: indent one level and the ')' indent at the same level of the keyword or function name
```
if (condition line 1 ..
    condition line 2 (indent to '(' above)
    condition line 3
) {
    // code block
}

foo(
    parameter1,
    parameter2,
    parameter3
);

```

## Bazel-only merge queue

`Merge readiness` preserves the existing required PR checks, including their
configured app bindings, but requires only `Bazel queue validation` on
`gh-readonly-queue/master/*` commits. The queue check succeeds only after every
job in the existing Bazel workflow succeeds; skipped, cancelled, missing, or
failed jobs do not pass. Bazel remains optional on ordinary PRs.

The trusted reporter runs from the default branch, never from PR or queue
code. It checks both PR-head and test-merge results, preferring matching
test-merge results per producer when present, and reconciles on
check/status and relevant workflow events. Head results from producers
absent on the test-merge commit remain required. Only the event's affected PRs or queue SHA are
reconciled; there are no scheduled or full-repository scans. Manual runs
require a `pull_request` number; rerun the relevant CI workflow to retry
queue reconciliation. A read-only job resolves the publication SHAs first. Report jobs serialize
fresh evaluation and publication by destination SHA across PR-head,
test-merge, and manual events, with independent jobs for unrelated SHAs. Existing PR pipelines,
tests, coverage reporting, Semgrep, and CodeQL remain unchanged. Queue refs
do not run those legacy pipelines or scans; no coverage-app changes are needed.

### Administrator activation after merging

**Activation blocked:** GitHub Actions does not uniquely identify this reporter.
Another workflow can emit a check named `Merge readiness`. Do not replace
existing required checks or activate aggregate enforcement until a separately
trusted reporter identity is configured. This decision is deferred; the steps
below describe the intended rollout, not permission to activate it now.

PRs associated with the same event combine test-merge results conservatively.
Actions checks are bound to their workflow, and independent producers
cannot mask failures. PR reconciliation failures revoke known PR-head statuses without invalidating
independently evaluated queue commits; queue errors are isolated per SHA.
Event PR metadata and an independent associated-PR lookup identify affected
heads without repository-wide discovery, including test-merge-to-head mapping.
Queue readiness requires the latest Bazel merge-group run/attempt to complete
successfully and all configured gates to pass; unfinished or missing gates
cannot reuse an earlier run's success. Run metadata is rechecked after reading
the latest jobs. Delayed events from older executions cannot override
verified completion of the current run. A queue SHA also identified as a PR head in the event payload is blocked
because one status cannot represent both policies independently.
Revocation remains best effort if all target discovery or status writes fail.

1. Run the `Merge readiness` workflow on `master` with a `pull_request`
   number and verify its status on that PR. The new trusted workflow cannot be exercised from this fork PR.
2. In **every** branch protection and ruleset applying to `master`, replace
   the individual required-status entries with only `Merge readiness`, using
   GitHub Actions as the expected source. Keeping the old individual entries
   would make the queue wait for checks that intentionally do not run there.
3. Preserve required reviews and other non-CI protections, then enable
   **Require merge queue**. Use a status-check timeout that accommodates the
   longest existing Bazel job plus runner waiting and reporter reconciliation.
4. Exclude `refs/heads/gh-readonly-queue/master/*` from unrelated broad
   branch-lifecycle rulesets, or provide a suitable queue bypass, so GitHub can
   create, update, and delete its temporary refs.

Azure CI must honor the YAML branch filters, not an override that includes
queue refs.

Keep `PR_CHECKS` in `.github/scripts/merge_readiness.py` synchronized with
future changes to the mandatory PR policy. This is aggregate enforcement:
the original individual required-status settings must be replaced, not retained.

When adding Bazel jobs, also update `queue-validation.needs` in
`.github/workflows/bazel.yml` so the queue gate still requires all of them.

Recommended queue status-check timeout: **180 minutes**.
