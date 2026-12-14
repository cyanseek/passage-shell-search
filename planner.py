"""CPU adapter for the PASSAGE elevation task."""

import ctypes as ct
import time
from pathlib import Path

import numpy as np
from passage_eval.protocol.contracts import PlanResult


def signature(path):
    solve = ct.CDLL(str(path)).route
    integer, real, ptr = ct.c_int, ct.c_double, ct.c_void_p
    solve.argtypes = [
        integer,
        integer,
        ptr,
        ptr,
        integer,
        integer,
        integer,
        integer,
        real,
        real,
        integer,
        integer,
        integer,
        ptr,
        ptr,
    ]
    solve.restype = integer
    return solve


class Planner:
    def __init__(self, *, device="cpu"):
        if device != "cpu":
            raise ValueError("This planner supports the CPU backend only")
        library = Path("/opt/shell-search/search.so")
        if not library.is_file():
            library = Path(__file__).resolve().with_name("search.so")
        self._route = signature(library)

    def plan(self, request):
        begin = time.perf_counter()
        limit = request.budget
        z = np.require(request.elevation, dtype=np.float64, requirements=["C", "A"])
        mask = np.ascontiguousarray(request.obstacles, dtype=np.uint8)
        if (
            z.ndim != 2
            or z.shape != mask.shape
            or request.cost_model != "elevation"
            or max(z.shape) > 256
            or min(z.shape) < 1
        ):
            raise ValueError("Expected matching elevation and obstacle grids of size 1..256")
        output = np.empty((z.size, 2), dtype=np.int32)
        counts = (ct.c_int * 4)()
        maxint = (1 << 31) - 1

        def cap(value):
            return maxint if value is None else min(int(value), maxint)

        remaining = request.remaining_wall_ms()
        if remaining is None:
            remaining = (limit.wall_time_ms or 5000) - (time.perf_counter() - begin) * 1000
        size = self._route(
            *z.shape,
            z.ctypes.data,
            mask.ctypes.data,
            *request.start,
            *request.goal,
            request.cost_weight,
            remaining,
            cap(limit.max_expansions),
            cap(limit.max_queue_operations),
            cap(limit.max_live_states),
            output.ctypes.data,
            ct.addressof(counts),
        )
        work = {
            "expansions": counts[0],
            "queue_operations": counts[1],
            "live_states": counts[2],
            "stale_pops": counts[3],
        }
        status = (
            "ok"
            if size > 0
            else {-1: "no_path", -2: "timeout", -3: "budget_exhausted"}.get(size, "runtime_error")
        )
        remaining = request.remaining_wall_ms()
        if remaining is not None and remaining <= 0:
            status = "timeout"
        return PlanResult(
            path=output[:size].copy() if status == "ok" else [],
            status=status,
            work=work,
            stage_work={"primary": dict(work)},
            precision="float64",
        )

    def close(self):
        self._route = None
