"""Change-test failures against the LKG baseline.

A change-specific test that fails the same way (test, arch and failure signature) at the LKG is a known LKG failure:
it is pre-existing on main or in the test environment, so it neither freezes staging nor blames a staging PR. Build
and BVT failures always block. Known failures are evidence on the LKG record (`LkgRecord.knownFailures`), written when
an LKG probe reproduces a failure and carried to the next LKG while they still fail or were not run; there is no
hand-maintained list.
"""

from . import TEST_ARCHITECTURES
from .models import RESULT_PASS


def key(failure):
    return (failure.get("test", ""), failure.get("arch", ""), failure.get("signature", ""))


def change_tests_only(legs):
    """True when the build and the BVT passed on every tested architecture, so every test failure is a change test."""
    return all((legs.get(arch) or {}).get("build") == "pass" and (legs.get(arch) or {}).get("bvt") == "pass"
               for arch in TEST_ARCHITECTURES)


def split(failures, known):
    """(blocking, known_hits): failures the LKG does not have with the same signature, and those it has. A failure
    without a signature never matches: it cannot show it fails the same way."""
    known_keys = {key(k) for k in known or () if k.get("signature")}
    blocking, hits = [], []
    for failure in failures or ():
        (hits if failure.get("signature") and key(failure) in known_keys else blocking).append(failure)
    return blocking, hits


def entry(failure, evidence, since):
    return {"test": failure.get("test", ""), "arch": failure.get("arch", ""),
            "signature": failure.get("signature", ""), "evidence": evidence, "since": since}


def inherit(previous, reproduced, tests_run):
    """Known failures for a new LKG: the previous LKG's known failures this run reproduced or did not run (not
    disproven); one that ran and passed is dropped."""
    ran = set(tests_run or ())
    hit = {key(f) for f in reproduced or ()}
    out, seen = [], set()
    for k in previous or ():
        if (key(k) in hit or k.get("test") not in ran) and key(k) not in seen:
            seen.add(key(k))
            out.append(dict(k))
    return out


def merge(known, additions):
    """`known` plus the `additions` it does not have yet (same test, arch and signature)."""
    out = [dict(k) for k in known or ()]
    seen = {key(k) for k in out}
    for a in additions or ():
        if key(a) not in seen:
            seen.add(key(a))
            out.append(dict(a))
    return out


def apply(run, known):
    """Split a failed run's change-test failures by the LKG's known failures (only when the build and the BVT passed
    everywhere: build and BVT failures always block). With only known failures left the run passes; otherwise the
    unknown ones stay as failures and `baselinePending` asks the LKG probe whether they are pre-existing."""
    if run.result == RESULT_PASS or not run.failures or run.buildErrors or run.infraReason \
            or not change_tests_only(run.legs):
        return run
    blocking, hits = split(run.failures, known)
    run.knownFailures = hits
    if run.incompleteJobs and not blocking:
        # Known failures from jobs that did not finish are not the full result: no pass, no LKG. Infra, not product.
        run.infraReason = "test job(s) did not finish: " + "; ".join(run.incompleteJobs)
        return run
    if blocking:
        run.failures, run.baselinePending = blocking, True
    else:
        run.failures, run.result = [], RESULT_PASS
    return run
