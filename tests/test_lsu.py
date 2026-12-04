import itertools
import random
import pytest
from pysat.examples.lsu import LSU
from pysat.examples.rc2 import RC2
from pysat.formula import WCNF


def test_get_model_returns_reusable_list():
    formula = WCNF()
    formula.append([1], weight=1)

    with LSU(formula, solver='g3') as lsu:
        assert lsu.solve() is True

        model = lsu.get_model()

        assert isinstance(model, list)
        assert lsu.get_model() == model



def brute_force_cost(hard, soft, nv):
    best = None
    for bits in itertools.product([False, True], repeat=nv):
        val = lambda l: bits[abs(l) - 1] == (l > 0)
        if all(any(val(l) for l in cl) for cl in hard):
            cost = sum(1 for cl in soft if not any(val(l) for l in cl))
            best = cost if best is None or cost < best else best
    return best


def make_wcnf(hard, soft):
    wcnf = WCNF()
    for cl in hard:
        wcnf.append(list(cl))
    for cl in soft:
        wcnf.append(list(cl), weight=1)
    return wcnf


def random_instance(seed, nv=5):
    rng = random.Random(seed)

    def clause():
        vs = rng.sample(range(1, nv + 1), rng.randint(1, 3))
        return [v if rng.random() < 0.5 else -v for v in vs]

    hard = [clause() for _ in range(rng.randint(0, 4))]
    soft = [clause() for _ in range(rng.randint(1, 6))]
    return hard, soft


@pytest.mark.parametrize('solver', ['g3', 'm22', 'cd19'])
@pytest.mark.parametrize('seed', range(15))
def test_lsu_matches_brute_force(solver, seed):
    hard, soft = random_instance(seed)
    best = brute_force_cost(hard, soft, 5)

    with LSU(make_wcnf(hard, soft), solver=solver) as lsu:
        if best is None:
            assert lsu.solve() is False
        else:
            assert lsu.solve() is True
            assert lsu.cost == best

            model = set(lsu.get_model())
            assert all(any(l in model for l in cl) for cl in hard)
            assert sum(1 for cl in soft if not any(l in model for l in cl)) == best


def test_lsu_does_not_modify_the_input_formula():
    hard, soft = [[-1, -2]], [[1], [2]]
    formula = make_wcnf(hard, soft)

    with LSU(formula) as lsu:
        assert lsu.solve() is True

    assert formula.hard == hard
    assert formula.soft == soft
    assert formula.nv == 2


def test_lsu_input_formula_can_be_reused_by_another_solver():
    formula = make_wcnf([[-1, -2]], [[1], [2]])

    with LSU(formula) as lsu:
        lsu.solve()
        cost = lsu.cost

    with RC2(formula) as rc2:
        rc2.compute()
        assert rc2.cost == cost == 1
