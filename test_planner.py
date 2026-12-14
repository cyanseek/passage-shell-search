"""Small, dataset-free checks against a forward shortest-path oracle."""

import heapq
import math
import unittest
from dataclasses import replace
from itertools import pairwise, product

import numpy as np
from passage_eval.protocol.contracts import BudgetSpec, PlanRequest

from planner import Planner


def request(z, mask):
    return PlanRequest(
        sample_id="fixture",
        elevation=np.asarray(z, dtype=np.float64),
        obstacles=np.asarray(mask, dtype=bool),
        start=(0, 0),
        goal=(len(z) - 1, len(z[0]) - 1),
        cost_model="elevation",
        cost_weight=62.4,
    )


def cost(req, a, b):
    z = req.elevation
    normalized = (float(z[b]) - float(z.min())) / (float(np.ptp(z)) or 1.0)
    return 30 * math.dist(a, b) * (1 + req.cost_weight * normalized)


def shortest(req):
    q = [(0.0, req.start)]
    dist = {req.start: 0.0}
    h, w = req.elevation.shape
    while q:
        d, cell = heapq.heappop(q)
        if d != dist[cell]:
            continue
        if cell == req.goal:
            return d
        for dr, dc in product((-1, 0, 1), repeat=2):
            neighbor = i, j = cell[0] + dr, cell[1] + dc
            if cell == neighbor or not (0 <= i < h and 0 <= j < w) or req.obstacles[neighbor]:
                continue
            total = d + cost(req, cell, neighbor)
            if total < dist.get(neighbor, math.inf):
                dist[neighbor] = total
                heapq.heappush(q, (total, neighbor))
    return math.inf


class Tests(unittest.TestCase):
    def setUp(self):
        self.solver = Planner()
        self.addCleanup(self.solver.close)

    def check_grid(self, req):
        expected = shortest(req)
        result = self.solver.plan(req)
        if math.isinf(expected):
            self.assertEqual(result.status, "no_path")
            return
        self.assertEqual(result.status, "ok")
        route = [tuple(map(int, xy)) for xy in result.path]
        self.assertEqual((route[0], route[-1]), (req.start, req.goal))
        for i, j in route:
            self.assertTrue(0 <= i < req.elevation.shape[0] and 0 <= j < req.elevation.shape[1])
            self.assertFalse(req.obstacles[i, j])
        total = 0.0
        for u, v in pairwise(route):
            self.assertEqual(max(abs(a - b) for a, b in zip(u, v)), 1)
            total += cost(req, u, v)
        self.assertTrue(math.isclose(total, expected, rel_tol=1e-12, abs_tol=1e-9))

    def test_diagonal_gap(self):
        self.check_grid(request([[8, 0], [1, 2]], [[0, 1], [1, 0]]))

    def test_flat_and_disconnected(self):
        flat = np.ones((4, 8))
        wall = np.zeros_like(flat)
        self.check_grid(request(flat, wall))
        wall[:, 3] = 1
        self.check_grid(request(flat, wall))

    def test_all_small_masks(self):
        terrain = [[-5, 20, 5], [1, 2, 100], [8, 0, 6]]
        for mask in product((0, 1), repeat=7):
            wall = np.asarray((0, *mask, 0)).reshape(3, 3)
            req = request(terrain, wall)
            self.check_grid(req)
            self.check_grid(replace(req, start=req.goal, goal=req.start))

    def test_limits_and_reuse(self):
        req = request(np.zeros((3, 7)), np.zeros((3, 7)))
        for key in ("max_expansions", "max_queue_operations", "max_live_states"):
            result = self.solver.plan(replace(req, budget=BudgetSpec(**{key: 1})))
            self.assertEqual(result.status, "budget_exhausted")
        self.assertEqual(self.solver.plan(replace(req, deadline_monotonic=0.0)).status, "timeout")
        self.check_grid(req)


if __name__ == "__main__":
    unittest.main()
