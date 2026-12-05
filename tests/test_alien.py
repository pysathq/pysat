import io
from pysat.formula import CNFPlus, WCNF, WCNFPlus

def dump(formula, format):
    fp = io.StringIO()
    formula.to_alien(fp, format=format)
    return fp.getvalue().splitlines()

def test_wcnf_soft_clause_relaxation():
    wcnf = WCNF()
    wcnf.append([1, 2])
    wcnf.append([-1, -2], weight=5)

    opb = dump(wcnf, 'opb')
    assert opb[0] == '* #variable= 3 #constraint= 2'
    assert opb[1] == 'min: +5 x3 ;'
    assert opb[3] == '+1 x3 -1 x1 -1 x2 >= -1 ;'

    lp = dump(wcnf, 'lp')
    assert lp[1] == 'obj: +5 x3'

    smt = dump(wcnf, 'smt')
    assert '(declare-fun x3 () Bool)' in smt
    assert '(assert-soft (not x3) :weight 5)' in smt

def test_wcnfplus_soft_clause_relaxation():
    wcnf = WCNFPlus()
    wcnf.append([1, 2])
    wcnf.append([-1, -2], weight=5)
    wcnf.append([[1, 2], 1], is_atmost=True)

    opb = dump(wcnf, 'opb')
    assert opb[0] == '* #variable= 3 #constraint= 3'
    assert opb[1] == 'min: +5 x3 ;'

def test_cnfplus_opb_header():
    cnf = CNFPlus()
    cnf.append([1])
    cnf.append([[1, 2, 3], 2], is_atmost=True)

    opb = dump(cnf, 'opb')
    assert opb[0] == '* #variable= 3 #constraint= 2'
