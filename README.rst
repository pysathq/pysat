PySAT: SAT technology in Python
===============================

|version|
|tests|
|downloads|
|license|
|sat18|
|sat24|

.. |version| image:: https://img.shields.io/pypi/v/python-sat
   :target: https://pysathq.github.io/

.. |tests| image:: https://img.shields.io/github/actions/workflow/status/pysathq/pysat/test.yml?label=tests
   :target: https://github.com/pysathq/pysat

.. |downloads| image:: https://img.shields.io/pypi/dm/python-sat
   :target: https://pypi.org/project/python-sat/

.. |license| image:: https://img.shields.io/github/license/pysathq/pysat
   :target: https://github.com/pysathq/pysat/blob/master/LICENSE.txt

.. |sat18| image:: https://img.shields.io/badge/doi-10.1007%2F978--3--319--94144--8_26-blue
   :target: https://doi.org/10.1007/978-3-319-94144-8_26

.. |sat24| image:: https://img.shields.io/badge/doi-10.4230%2FLIPICS.SAT.2024.16-blue
   :target: https://doi.org/10.4230/LIPIcs.SAT.2024.16

PySAT is a Python (2.7, 3.4+) toolkit, which aims at providing a simple and
unified interface to a number of state-of-art `Boolean satisfiability (SAT)
<https://en.wikipedia.org/wiki/Boolean_satisfiability_problem>`__ solvers as
well as to a variety of cardinality and pseudo-Boolean encodings. The purpose
of PySAT is to enable researchers working on SAT and its applications and
generalizations to easily prototype with SAT oracles in Python while
exploiting incrementally the power of the original low-level implementations
of modern SAT solvers.

PySAT can be helpful when solving problems in `NP
<https://en.wikipedia.org/wiki/NP_(complexity)>`__ but also `beyond NP
<https://web.archive.org/web/http://beyondnp.org/>`__. For instance, PySAT is
handy when one needs to quickly implement a MaxSAT solver, an MUS/MCS
extractor or enumerator, an abstraction-based QBF solver, or any other kind of
tool solving an application problem with the (potentially *multiple* and/or
*incremental*) use of a SAT oracle.

.. image:: web/medals.svg
   :width: 270 px
   :align: right

Features
--------

PySAT integrates a number of widely used state-of-the-art SAT solvers. All the
provided solvers are the original low-level implementations installed along
with PySAT. Note that the solvers' source code *is not* a part of the
project's source tree and is downloaded and patched at every PySAT
installation. Note that originally the solvers' source code was not
distributed with PySAT, which resulted in sequence of download and patch
operations for each solver during each installation of PySAT. This, however,
causes serious issues in case of using a proxy. As a result and since version
0.1.6.dev1, PySAT includes the solvers' archive files in the distribution.

Currently, the following SAT solvers are supported (at this point, for
Minisat-based solvers only *core* versions are integrated):

-  CaDiCaL (`rel-1.0.3 <https://github.com/arminbiere/cadical>`__)
-  CaDiCaL (`rel-1.5.3 <https://github.com/arminbiere/cadical>`__)
-  CaDiCaL (`rel-1.9.5 <https://github.com/arminbiere/cadical>`__)
-  CaDiCaL (`rel-3.0.0 <https://github.com/arminbiere/cadical>`__)
-  Glucose (`3.0 <http://www.labri.fr/perso/lsimon/glucose/>`__)
-  Glucose (`4.1 <http://www.labri.fr/perso/lsimon/glucose/>`__)
-  Glucose (`4.2.1 <http://www.labri.fr/perso/lsimon/glucose/>`__)
-  Kissat (`rel-4.0.4 <https://github.com/arminbiere/kissat>`__)
-  Lingeling (`bbc-9230380-160707 <http://fmv.jku.at/lingeling/>`__)
-  MapleLCMDistChronoBT (`SAT competition 2018 version <http://sat2018.forsyte.tuwien.ac.at/solvers/main_and_glucose_hack/>`__)
-  MapleCM (`SAT competition 2018 version <http://sat2018.forsyte.tuwien.ac.at/solvers/main_and_glucose_hack/>`__)
-  Maplesat (`MapleCOMSPS_LRB <https://sites.google.com/a/gsd.uwaterloo.ca/maplesat/>`__)
-  Mergesat (`3.0 <https://github.com/conp-solutions/mergesat>`__)
-  Minicard (`1.2 <https://github.com/liffiton/minicard>`__)
-  Minisat (`2.2 release <http://minisat.se/MiniSat.html>`__)
-  Minisat (`GitHub version <https://github.com/niklasso/minisat>`__)
-  Minisat (`with IPASIR-UP support <https://github.com/hchenqide/minisat>`__)

In order to make SAT-based prototyping easier, PySAT integrates a variety of
cardinality encodings. All of them are implemented from scratch in C++. The
list of cardinality encodings included is the following:

-  pairwise [8]_
-  bitwise [8]_
-  sequential counters [9]_
-  sorting networks [4]_
-  cardinality networks [2]_
-  ladder/regular [1]_ [5]_
-  totalizer [3]_
-  modulo totalizer [7]_
-  iterative totalizer [6]_

.. [1] Carlos Ansótegui, Felip Manyà. *Mapping Problems with Finite-Domain
   Variables to Problems with Boolean Variables*. SAT (Selected Papers) 2004.
   pp. 1-15

.. [2] Roberto Asin, Robert Nieuwenhuis, Albert Oliveras,
   Enric Rodriguez-Carbonell. *Cardinality Networks and Their Applications*.
   SAT 2009. pp. 167-180

.. [3] Olivier Bailleux, Yacine Boufkhad. *Efficient CNF Encoding of Boolean
   Cardinality Constraints*. CP 2003. pp. 108-122

.. [4] Kenneth E. Batcher. *Sorting Networks and Their Applications*.
   AFIPS Spring Joint Computing Conference 1968. pp. 307-314

.. [5] Ian P. Gent, Peter Nightingale. *A New Encoding of Alldifferent Into
   SAT*. In International workshop on modelling and reformulating constraint
   satisfaction problems 2004. pp. 95-110

.. [6] Ruben Martins, Saurabh Joshi, Vasco M. Manquinho, Inês Lynce.
   *Incremental Cardinality Constraints for MaxSAT*. CP 2014. pp. 531-548

.. [7] Toru Ogawa, Yangyang Liu, Ryuzo Hasegawa, Miyuki Koshimura,
   Hiroshi Fujita. *Modulo Based CNF Encoding of Cardinality Constraints and
   Its Application to MaxSAT Solvers*. ICTAI 2013. pp. 9-17

.. [8] Steven David Prestwich. *CNF Encodings*. Handbook of Satisfiability.
   2009. pp. 75-97

.. [9] Carsten Sinz. *Towards an Optimal CNF Encoding of Boolean
   Cardinality Constraints*. CP 2005. pp. 827-831

Furthermore, PySAT supports a number of encodings of pseudo-Boolean
constraints listed below. This is done by exploiting a third-party library
`Pindakaas <https://pypi.org/project/pindakaas/>`__ [10]_.

-  binary decision diagrams (BDD) [11]_ [12]_
-  sequential weight counters [13]_
-  sorting networks [11]_
-  adder networks [11]_
-  binary merge [14]_
-  the watchdog encoding [15]_
-  the generalized totalizer [16]_
-  and the mixed radix encoding [17]_

.. [10] Hendrik Bierlee, Jip J. Dekker. *Pindakaas*. Software.
    https://doi.org/10.5281/zenodo.10851855

.. [11] Niklas Eén, Niklas Sörensson. *Translating Pseudo-Boolean
    Constraints into SAT*. JSAT. vol. 2(1-4). 2006. pp. 1-26

.. [12] Ignasi Abío, Robert Nieuwenhuis, Albert Oliveras,
    Enric Rodríguez-Carbonell. *BDDs for Pseudo-Boolean Constraints -
    Revisited*. SAT. 2011. pp. 61-75

.. [13] Steffen Hölldobler, Norbert Manthey, Peter Steinke. *A Compact
    Encoding of Pseudo-Boolean Constraints into SAT*. KI. 2012.
    pp. 107-118

.. [14] Norbert Manthey, Tobias Philipp, Peter Steinke. *A More Compact
    Translation of Pseudo-Boolean Constraints into CNF Such That
    Generalized Arc Consistency Is Maintained*. KI. 2014. pp. 123-134

.. [15] Olivier Bailleux, Yacine Boufkhad, Olivier Roussel. *New Encodings
    of Pseudo-Boolean Constraints into CNF*. SAT 2009. pp. 181-194

.. [16] Saurabh Joshi, Ruben Martins, Vasco Manquinho. *Generalized Totalizer
    Encoding for Pseudo-Boolean Constraints*. CP 2015. pp. 200-209

.. [17] Anpeng Zha, Miyuki Koshimura, Hiroshi Fujita. *N-level Modulo-based
    CNF Encodings of Pseudo-Boolean Constraints for MaxSAT*. Constraints
    24(2). 2019. pp. 133-161

Finally, PySAT now supports arbitrary Boolean formulas with on-the-fly
clausification [24]_ and provides (pre-)processing functionality [25]_ by
exposing an interface to CaDiCaL's (version 1.5.3) preprocessor as well as
external user-defined engines following the IPASIR-UP interface [26]_.

.. [24] G. S. Tseitin. *On the complexity of derivations in the propositional
   calculus*.  Studies in Mathematics and Mathematical Logic, Part II. pp.
   115–125, 1968

.. [25] Armin Biere, Matti Järvisalo, Benjamin Kiesl. *Preprocessing in SAT
   Solving*. In *Handbook of Satisfiability - Second Edition*. pp. 391-435

.. [26] Katalin Fazekas, Aina Niemetz, Mathias Preiner, Markus Kirchweger,
   Stefan Szeider, Armin Biere. *IPASIR-UP: User Propagators for CDCL*. SAT.
   2023. pp. 8:1-8:13

Usage
-----

Boolean variables in PySAT are represented as natural identifiers, e.g. numbers
from :math:`\mathbb{N}_{>0}`. A *literal* in PySAT is assumed to be an integer,
e.g. ``-1`` represents a literal :math:`\neg{x_1}` while :math:`5` represents a
literal :math:`x_5`.  A *clause* is a list of literals, e.g. ``[-3, -2]`` is a
clause :math:`(\neg{x_3} \vee \neg{x_2})`.

The following is a trivial example of PySAT usage:

.. code:: python

    >>> from pysat.solvers import Glucose3
    >>>
    >>> g = Glucose3()
    >>> g.add_clause([-1, 2])
    >>> g.add_clause([-2, 3])
    >>> print(g.solve())
    >>> print(g.get_model())
    ...
    True
    [-1, -2, -3]

Another example shows how to extract *unsatisfiable cores* from a SAT
solver given an unsatisfiable set of clauses:

.. code:: python

    >>> from pysat.solvers import Minisat22
    >>>
    >>> with Minisat22(bootstrap_with=[[-1, 2], [-2, 3]]) as m:
    ...     print(m.solve(assumptions=[1, -3]))
    ...     print(m.get_core())
    ...
    False
    [-3, 1]

Finally, the following example gives an idea of how one can extract a
*proof* (supported by Glucose3, Glucose4, and Lingeling only):

.. code:: python

    >>> from pysat.formula import CNF
    >>> from pysat.solvers import Lingeling
    >>>
    >>> formula = CNF()
    >>> formula.append([-1, 2])
    >>> formula.append([1, -2])
    >>> formula.append([-1, -2])
    >>> formula.append([1, 2])
    >>>
    >>> with Lingeling(bootstrap_with=formula.clauses, with_proof=True) as l:
    ...     if l.solve() == False:
    ...         print(l.get_proof())
    ...
    ['2 0', '1 0', '0']

PySAT usage is detailed in the `provided examples
<https://github.com/pysathq/pysat/tree/master/examples>`__. For instance, one
can find simple PySAT-based implementations of

-  Fu&Malik algorithm for MaxSAT [18]_
-  RC2/OLLITI algorithm for MaxSAT [22]_ [23]_
-  CLD-like algorithm for MCS extraction and enumeration [20]_
-  LBX-like algorithm for MCS extraction and enumeration [21]_
-  Deletion-based MUS extraction [19]_

.. [18] Zhaohui Fu, Sharad Malik. *On Solving the Partial MAX-SAT Problem*.
   SAT 2006. pp. 252-265

.. [19] Joao Marques Silva. *Minimal Unsatisfiability: Models, Algorithms and
   Applications*. ISMVL 2010. pp. 9-14

.. [20] Joao Marques-Silva, Federico Heras, Mikolas Janota, Alessandro Previti,
   Anton Belov. *On Computing Minimal Correction Subsets*. IJCAI 2013. pp.
   615-622

.. [21] Carlos Mencia, Alessandro Previti, Joao Marques-Silva. *Literal-Based
   MCS Extraction*. IJCAI 2015. pp. 1973-1979

.. [22] António Morgado, Carmine Dodaro, Joao Marques-Silva. *Core-Guided
   MaxSAT with Soft Cardinality Constraints*. CP 2014. pp. 564-573

.. [23] António Morgado, Alexey Ignatiev, Joao Marques-Silva. *MSCG: Robust
   Core-Guided MaxSAT Solving. System Description*. JSAT 2015. vol. 9,
   pp. 129-134

The examples are installed with PySAT as a subpackage and, thus, they can be
accessed internally in Python:

.. code:: python

    >>> from pysat.formula import CNF
    >>> from pysat.examples.lbx import LBX
    >>>
    >>> formula = CNF(from_file='input.cnf')
    >>> mcsls = LBX(formula)
    >>>
    >>> for mcs in mcsls.enumerate():
    ...     print(mcs)

Alternatively, they can be used as standalone executables, e.g. like this:

::

   $ lbx.py -e all -d -s g4 -v another-input.wcnf

Installation
------------

There are several ways to install PySAT. At this point, either way assumes you
are using a POSIX-compliant operating system with GNU `make
<https://www.gnu.org/software/make/>`__ and `patch
<http://savannah.gnu.org/projects/patch/>`__ installed and available from the
command line. Installation also relies on a C/C++ compiler supporting C++11,
e.g. `GCC <https://gcc.gnu.org/>`__ or `Clang <https://clang.llvm.org/>`__, as
well as the ``six`` `Python package <https://pypi.org/project/six/>`__.
Finally, in order to compile "C extensions" included as modules, the installer
requires the headers of `Python <https://www.python.org/>`__ and `zlib
<https://www.zlib.net/>`__. Both can be installed using the standard package
repositories.

Note that although version `0.1.5.dev1` of PySAT brings Microsoft Windows
support, the toolkit was not extensively tested on this system. If you find
out that something is broken on Windows, please, `let us know
<https://github.com/pysathq/pysat/issues>`__. Your input is important.

Also note that using Clang is preferred on MacOS as there may be an issue with
GCC *being unaware of* the command-line option ``--stdlib=libc++``. Clang is
available on MacOS by default. To enforce the installer to use it, you need to
set the environment variable ``CC`` to ``/usr/bin/clang``. For that, do
``export CC=/usr/bin/clang`` if using Bash, or ``setenv CC /usr/bin/clang`` if
using tsch. *This is not needed on Linux!*

Once all the prerequisites are installed, the simplest way to get and start
using PySAT is to install the latest stable release of the toolkit from `PyPI
<https://pypi.org/>`__:

::

    $ pip install python-sat[aiger,approxmc,cryptosat,pb]

We encourage you to install the *optional* dependencies `pb`, `aiger`,
`approxmc`, and `cryptosat` as in the previous command. However, if it cannot
be done (e.g. if their installation fails), you can install PySAT with the
functionality of `aiger`, `approxmc`, `cryptosat`, and `pb` disabled:

::

    $ pip install python-sat

Once installed from PyPI, the toolkit at a later stage can be updated in the
following way:

::

    $ pip install -U python-sat

.. note::

    For some shells, e.g. *zsh*, you may need to put the package names into
    single quotes, i.e. use ``pip install 'python-sat[aiger,approxmc,pb]'``.

Alternatively, one can clone `the repository
<https://github.com/pysathq/pysat>`__ and execute the following command in the
local copy:

::

    $ python setup.py install

This will install the toolkit into the system's Python path. If another
destination directory is preferred, it can be set by

::

    $ python setup.py install --prefix=<where-to-install>

Both options (i.e. via ``pip`` or ``setup.py``) are supposed to download
and compile all the supported SAT solvers as well as prepare the
installation of PySAT.

Testing
-------

PySAT's test suite lives in the ``tests/`` directory at the repository root.
Each test module is named ``test_<topic>.py`` and contains plain ``pytest``
test functions (not ``unittest.TestCase`` classes); a test is any function
whose name starts with ``test_``. Shared fixtures and collection hooks are
defined in ``tests/conftest.py`` (for example, tests whose node id contains
``ergo`` are automatically skipped on platforms where the Ergo solver is not
built).

To run the tests you first need an installed copy of PySAT, including its
compiled C/C++ extensions. From a clean checkout this is typically:

::

    $ pip install -r requirements.txt
    $ pip install pytest
    $ python setup.py install

Then, from the repository root, run the whole suite exactly as the project's
continuous integration does:

::

    $ PYTHONHASHSEED=0 pytest -v

To run a single test module or a single test function, pass its path (and,
optionally, node id) to ``pytest``:

::

    $ PYTHONHASHSEED=0 pytest -v tests/test_idpool.py
    $ PYTHONHASHSEED=0 pytest -v tests/test_idpool.py::test_idpool_neg

When adding tests for new code, create a new ``tests/test_<topic>.py`` module
(or extend an existing one), import the relevant PySAT modules and write
``test_*`` functions using plain ``assert`` statements. Keep test names
descriptive and avoid relying on solver-specific features that may not be
available on every platform; tests that genuinely require Ergo will be skipped
automatically where appropriate.


Citation
--------

If PySAT has been significant to a project that leads to an academic
publication, please, acknowledge that fact by citing PySAT:

::

    @inproceedings{imms-sat18,
      author    = {Alexey Ignatiev and
                   Antonio Morgado and
                   Joao Marques{-}Silva},
      title     = {{PySAT:} {A} {Python} Toolkit for Prototyping
                   with {SAT} Oracles},
      booktitle = {SAT},
      pages     = {428--437},
      year      = {2018},
      url       = {https://doi.org/10.1007/978-3-319-94144-8_26},
      doi       = {10.1007/978-3-319-94144-8_26}
    }

    @inproceedings{itk-sat24,
      author    = {Alexey Ignatiev and Zi Li Tan and Christos Karamanos},
      title     = {Towards Universally Accessible {SAT} Technology},
      booktitle = {SAT},
      pages     = {4:1--4:11},
      year      = {2024},
      url       = {https://doi.org/10.4230/LIPIcs.SAT.2024.16},
      doi       = {10.4230/LIPICS.SAT.2024.16},
    }

To-Do
-----

PySAT toolkit is a work in progress. Although it can already be helpful in many
practical settings (and it **was** successfully applied by its authors for a
number of times), it would be great if some of the following additional
features were implemented:

-  more SAT solvers to support (e.g. `RISS
   <http://tools.computational-logic.org/content/riss.php>`__, `Intel (R) SAT
   Solver <https://github.com/alexander-nadel/intel_sat_solver>`__ among many
   others)

-  lower level access to some of the solvers' internal parameters
   (e.g. *variable activities*, etc.)

These will require a significant effort to be made. Therefore, we would like
to encourage the SAT community to contribute and make PySAT a tool for an easy
and comfortable day-to-day use. :)

License
-------

PySAT is licensed under `MIT <LICENSE.txt>`__.
