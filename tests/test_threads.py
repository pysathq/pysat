from concurrent.futures import ThreadPoolExecutor
from pysat.engines import Propagator
from pysat.solvers import Solver, ergo_present
import pytest
import random
import sys


SOLVERS = ['cadical195', 'cadical300', 'minisatep'] + (['ergo'] if ergo_present else [])


class Observer(Propagator):
    """
        Observes the assignments and propagates nothing, but fails in
        propagate() if asked to.
    """

    def __init__(self, fail):
        super().__init__()
        self.fail = fail

    def on_assignment(self, lit, fixed=False):
        pass

    def propagate(self):
        if self.fail:
            raise ValueError('failure')
        return []

    def decide(self):
        return 0

    def check_model(self, model):
        return True

    def add_clause(self):
        return []


@pytest.mark.parametrize('solver_name', SOLVERS)
def test_propagator_failure_in_another_thread(solver_name):
    # random 3-SAT near the threshold
    rng = random.Random(0)
    clauses = [[v if rng.random() < .5 else -v for v in rng.sample(range(1, 81), 3)]
               for _ in range(340)]

    with Solver(name=solver_name, bootstrap_with=clauses) as solver:
        expected = solver.solve()

    def run(fail):
        with Solver(name=solver_name, bootstrap_with=clauses) as solver:
            solver.connect_propagator(Observer(fail))
            for v in range(1, 81):
                solver.observe(v)

            # a failure must be reported in its own thread only
            if fail:
                with pytest.raises(ValueError):
                    solver.solve()
            else:
                assert solver.solve() == expected

    # frequent thread switches make the solving calls overlap
    interval = sys.getswitchinterval()
    sys.setswitchinterval(1e-6)
    try:
        with ThreadPoolExecutor(8) as pool:
            list(pool.map(run, [False, True] * 20))
    finally:
        sys.setswitchinterval(interval)
