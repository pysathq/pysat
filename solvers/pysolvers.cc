/*
 * pysolvers.cc
 *
 *  Created on: Nov 26, 2016
 *      Author: aign
 */

#ifdef _MSC_VER
#define setlinebuf(a)
#endif

#define PY_SSIZE_T_CLEAN

#include <algorithm>
#include <climits>
#include <Python.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <vector>

#ifdef WITH_CADICAL103
#include "cadical103/cadical.hpp"
#endif

#ifdef WITH_CADICAL153
#include "cadical153/cadical.hpp"
#endif

#ifdef WITH_CADICAL195
#include "cadical195/cadical.hpp"
#endif

#ifdef WITH_CADICAL300
#include "cadical300/cadical.hpp"
#endif

#ifdef WITH_ERGO
extern "C" {
#include "ergo/pysat_shim.h"
}
#endif

#ifdef WITH_GLUECARD30
#include "gluecard30/core/Solver.h"
#endif

#ifdef WITH_GLUECARD41
#include "gluecard41/core/Solver.h"
#endif

#ifdef WITH_GLUCOSE30
#include "glucose30/core/Solver.h"
#endif

#ifdef WITH_GLUCOSE41
#include "glucose41/core/Solver.h"
#endif

#ifdef WITH_GLUCOSE421
#include "glucose421/core/Solver.h"
#endif

#ifdef WITH_LINGELING
#include "lingeling/lglib.h"
#endif

#ifdef WITH_MAPLECHRONO
#include "maplechrono/core/Solver.h"
#endif

#ifdef WITH_MAPLECM
#include "maplecm/core/Solver.h"
#endif

#ifdef WITH_MAPLESAT
#include "maplesat/core/Solver.h"
#endif

#ifdef WITH_MERGESAT3
#include "mergesat3/core/Solver.h"
#endif

#ifdef WITH_MINICARD
#include "minicard/core/Solver.h"
#endif

#ifdef WITH_MINISAT22
#include "minisat22/core/Solver.h"
#endif

#ifdef WITH_MINISATGH
#include "minisatgh/core/Solver.h"
#endif

#ifdef WITH_MINISATEP
#include "minisatep/core/Solver.h"
#endif

#ifdef WITH_KISSAT404
extern "C" {
#include "kissat404/src/kissat.h"
}
#endif

using namespace std;

// Translate a Minisat-family solver's OutOfMemoryException (thrown from mtl/XAlloc.h
// when the int32 region/vector allocator overflows) into a Python MemoryError. The
// macro is parameterized by the solver's (patched) namespace because each solver
// defines OutOfMemoryException in its own namespace and this file carries no per-solver
// 'using namespace', so an unqualified catch would not resolve to a single type.
#define PYSAT_CATCH_OOM(ns) \
	catch (ns::OutOfMemoryException &) { \
		PyErr_SetString(PyExc_MemoryError, \
			"Solver ran out of addressable memory (int32 allocator limit exceeded)"); \
		return NULL; \
	}

// docstrings
//=============================================================================
static char    module_docstring[] = "This module provides a wrapper interface "
                                    "for several SAT solvers.";
static char       new_docstring[] = "Create a new solver object.";
static char       set_docstring[] = "Set a value of a solver's parameter.";
static char     addcl_docstring[] = "Add a clause to formula.";
static char     addam_docstring[] = "Add an atmost constraint to formula "
                                    "(for Minicard only).";
static char     solve_docstring[] = "Solve a given CNF instance.";
static char       lim_docstring[] = "Solve a given CNF instance within a budget.";
static char   process_docstring[] = "(Pre)process a given CNF formula using "
                                    "the CaDiCaL 1.5.3 preprocessor";
static char   restore_docstring[] = "Reconstruct the model to a CNF formula "
                                    "from the model for its processed version";
static char      prop_docstring[] = "Propagate a given set of literals.";
static char     flipb_docstring[] = "Run local search guided by weighted literal "
                                    "preferences (CaDiCaL 3.0.0 only).";
static char    phases_docstring[] = "Set variable polarities.";
static char   setacts_docstring[] = "Set variable activities.";
static char   getacts_docstring[] = "Get variable activities.";
static char   cbudget_docstring[] = "Set limit on the number of conflicts.";
static char   pbudget_docstring[] = "Set limit on the number of propagations.";
static char   dbudget_docstring[] = "Set limit on the number of decisions "
                                    "(CaDiCaL only).";
static char interrupt_docstring[] = "Interrupt SAT solver execution "
                                    "(not supported by lingeling and CaDiCaL).";
static char  clearint_docstring[] = "Clear interrupt indicator flag.";
static char   setincr_docstring[] = "Set incremental mode (for Glucose3 only).";
static char   tracepr_docstring[] = "Trace resolution proof.";
static char   flushpr_docstring[] = "Flush the proof trace stream.";
static char      core_docstring[] = "Get an unsatisfiable core if formula is UNSAT.";
static char     model_docstring[] = "Get a model if formula is SAT.";
static char     nvars_docstring[] = "Get number of variables used by the solver.";
static char     dvars_docstring[] = "Declare variables of the solver, protecting "
                                    "them from internal use (CaDiCaL 3.0.0 only).";
static char   applyjw_docstring[] = "Compute and apply Ergo JW scores now.";
static char      ncls_docstring[] = "Get number of clauses used by the solver.";
static char       del_docstring[] = "Delete a previously created solver object.";
static char  acc_stat_docstring[] = "Get accumulated stats from the solver.";
static char  setstart_docstring[] = "Set (warm) start mode for the solver.";
static char     pconn_docstring[] = "Attach an external propagator "
                                    "(CaDiCaL 1.9.5 only).";
static char  pdisconn_docstring[] = "Disconnect external propagator, which also resets of 'observed' flags "
                                    "(CaDiCaL 1.9.5 only).";
static char   penable_docstring[] = "Enable an external propagator "
                                    "(CaDiCaL 1.9.5 only).";
static char  pdisable_docstring[] = "Disable an external propagator "
                                    "(CaDiCaL 1.9.5 only).";
static char   pactive_docstring[] = "Return the status of external propagator "
                                    "(CaDiCaL 1.9.5 only).";
static char  vobserve_docstring[] = "Mark a variable as 'observed' "
                                    "(CaDiCaL 1.9.5 only).";
static char   vignore_docstring[] = "Remove the 'observed' flag for a variable "
                                    "(CaDiCaL 1.9.5 only).";
static char    vreset_docstring[] = "Remove all the 'observed' variable flags"
                                    "(CaDiCaL 1.9.5 only).";
static char  isdeclit_docstring[] = "Get reason of valid observed literal "
                                    "(CaDiCaL 1.9.5 only).";
static char  set_rnd_seed_docstring[] =          "Set PNRG seed "
                                                 "(Glucose 4.2.1 only).";
static char  set_rnd_freq_docstring[] =          "Set frequency of random decisions "
                                                 "(Glucose 4.2.1 only).";
static char  set_rnd_pol_docstring[]  =          "Randomize polarities on branching "
                                                 "(Glucose 4.2.1 only).";
static char  set_rnd_init_act_docstring[] =      "Randomize initial activities "
                                                 "(Glucose 4.2.1 only).";
static char  set_rnd_first_descent_docstring[] = "Randomize decisions until first conflict "
                                                 "(Glucose 4.2.1 only).";


static PyObject *SATError;
static jmp_buf env;

// function declaration for functions available in module
//=============================================================================
extern "C" {
	// solver-independent
	static PyObject *py_flushpr              (PyObject *, PyObject *);

#ifdef WITH_CADICAL103
	static PyObject *py_cadical103_new       (PyObject *, PyObject *);
	static PyObject *py_cadical103_add_cl    (PyObject *, PyObject *);
	static PyObject *py_cadical103_solve     (PyObject *, PyObject *);
	static PyObject *py_cadical103_solve_lim (PyObject *, PyObject *);
	static PyObject *py_cadical103_cbudget   (PyObject *, PyObject *);
	static PyObject *py_cadical103_dbudget   (PyObject *, PyObject *);
	static PyObject *py_cadical103_tracepr   (PyObject *, PyObject *);
	static PyObject *py_cadical103_core      (PyObject *, PyObject *);
	static PyObject *py_cadical103_model     (PyObject *, PyObject *);
	static PyObject *py_cadical103_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_cadical103_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_cadical103_del       (PyObject *, PyObject *);
	static PyObject *py_cadical103_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_CADICAL153
	static PyObject *py_cadical153_new       (PyObject *, PyObject *);
	static PyObject *py_cadical153_set       (PyObject *, PyObject *);
	static PyObject *py_cadical153_add_cl    (PyObject *, PyObject *);
	static PyObject *py_cadical153_process   (PyObject *, PyObject *);
	static PyObject *py_cadical153_restore   (PyObject *, PyObject *);
	static PyObject *py_cadical153_solve     (PyObject *, PyObject *);
	static PyObject *py_cadical153_solve_lim (PyObject *, PyObject *);
	static PyObject *py_cadical153_propagate (PyObject *, PyObject *);
	static PyObject *py_cadical153_setphases (PyObject *, PyObject *);
	static PyObject *py_cadical153_cbudget   (PyObject *, PyObject *);
	static PyObject *py_cadical153_dbudget   (PyObject *, PyObject *);
	static PyObject *py_cadical153_tracepr   (PyObject *, PyObject *);
	static PyObject *py_cadical153_core      (PyObject *, PyObject *);
	static PyObject *py_cadical153_model     (PyObject *, PyObject *);
	static PyObject *py_cadical153_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_cadical153_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_cadical153_del       (PyObject *, PyObject *);
	static PyObject *py_cadical153_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_CADICAL195
	static PyObject *py_cadical195_new       (PyObject *, PyObject *);
	static PyObject *py_cadical195_set       (PyObject *, PyObject *);
	static PyObject *py_cadical195_add_cl    (PyObject *, PyObject *);
	static PyObject *py_cadical195_process   (PyObject *, PyObject *);
	static PyObject *py_cadical195_restore   (PyObject *, PyObject *);
	static PyObject *py_cadical195_solve     (PyObject *, PyObject *);
	static PyObject *py_cadical195_solve_lim (PyObject *, PyObject *);
	static PyObject *py_cadical195_propagate (PyObject *, PyObject *);
	static PyObject *py_cadical195_setphases (PyObject *, PyObject *);
	static PyObject *py_cadical195_cbudget   (PyObject *, PyObject *);
	static PyObject *py_cadical195_dbudget   (PyObject *, PyObject *);
	static PyObject *py_cadical195_tracepr   (PyObject *, PyObject *);
	static PyObject *py_cadical195_core      (PyObject *, PyObject *);
	static PyObject *py_cadical195_model     (PyObject *, PyObject *);
	static PyObject *py_cadical195_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_cadical195_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_cadical195_del       (PyObject *, PyObject *);
	static PyObject *py_cadical195_acc_stats (PyObject *, PyObject *);
	static PyObject *py_cadical195_pconn     (PyObject *, PyObject *);
	static PyObject *py_cadical195_pdisconn  (PyObject *, PyObject *);
	static PyObject *py_cadical195_penable   (PyObject *, PyObject *);
	static PyObject *py_cadical195_pdisable  (PyObject *, PyObject *);
	static PyObject *py_cadical195_pactive   (PyObject *, PyObject *);
	static PyObject *py_cadical195_vobserve  (PyObject *, PyObject *);
	static PyObject *py_cadical195_vignore   (PyObject *, PyObject *);
	static PyObject *py_cadical195_vreset    (PyObject *, PyObject *);
	static PyObject *py_cadical195_isdeclit  (PyObject *, PyObject *);
#endif
#ifdef WITH_CADICAL300
	static PyObject *py_cadical300_new       (PyObject *, PyObject *);
	static PyObject *py_cadical300_set       (PyObject *, PyObject *);
	static PyObject *py_cadical300_add_cl    (PyObject *, PyObject *);
	static PyObject *py_cadical300_process   (PyObject *, PyObject *);
	static PyObject *py_cadical300_restore   (PyObject *, PyObject *);
	static PyObject *py_cadical300_flipbits  (PyObject *, PyObject *);
	static PyObject *py_cadical300_solve     (PyObject *, PyObject *);
	static PyObject *py_cadical300_solve_lim (PyObject *, PyObject *);
	static PyObject *py_cadical300_propagate (PyObject *, PyObject *);
	static PyObject *py_cadical300_setphases (PyObject *, PyObject *);
	static PyObject *py_cadical300_cbudget   (PyObject *, PyObject *);
	static PyObject *py_cadical300_dbudget   (PyObject *, PyObject *);
	static PyObject *py_cadical300_tracepr   (PyObject *, PyObject *);
	static PyObject *py_cadical300_core      (PyObject *, PyObject *);
	static PyObject *py_cadical300_model     (PyObject *, PyObject *);
	static PyObject *py_cadical300_dec_vars  (PyObject *, PyObject *);
	static PyObject *py_cadical300_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_cadical300_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_cadical300_del       (PyObject *, PyObject *);
	static PyObject *py_cadical300_acc_stats (PyObject *, PyObject *);
	static PyObject *py_cadical300_pconn     (PyObject *, PyObject *);
	static PyObject *py_cadical300_pdisconn  (PyObject *, PyObject *);
	static PyObject *py_cadical300_penable   (PyObject *, PyObject *);
	static PyObject *py_cadical300_pdisable  (PyObject *, PyObject *);
	static PyObject *py_cadical300_pactive   (PyObject *, PyObject *);
	static PyObject *py_cadical300_vobserve  (PyObject *, PyObject *);
	static PyObject *py_cadical300_vignore   (PyObject *, PyObject *);
	static PyObject *py_cadical300_vreset    (PyObject *, PyObject *);
	static PyObject *py_cadical300_isdeclit  (PyObject *, PyObject *);
#endif
#ifdef WITH_ERGO
	static PyObject *py_ergo_new       (PyObject *, PyObject *);
	static PyObject *py_ergo_set_start (PyObject *, PyObject *);
	static PyObject *py_ergo_add_cl    (PyObject *, PyObject *);
	static PyObject *py_ergo_solve     (PyObject *, PyObject *);
	static PyObject *py_ergo_solve_lim (PyObject *, PyObject *);
	static PyObject *py_ergo_propagate (PyObject *, PyObject *);
	static PyObject *py_ergo_apply_jw  (PyObject *, PyObject *);
	static PyObject *py_ergo_setphases (PyObject *, PyObject *);
	static PyObject *py_ergo_cbudget   (PyObject *, PyObject *);
	static PyObject *py_ergo_pbudget   (PyObject *, PyObject *);
	static PyObject *py_ergo_interrupt (PyObject *, PyObject *);
	static PyObject *py_ergo_clearint  (PyObject *, PyObject *);
	static PyObject *py_ergo_core      (PyObject *, PyObject *);
	static PyObject *py_ergo_model     (PyObject *, PyObject *);
	static PyObject *py_ergo_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_ergo_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_ergo_del       (PyObject *, PyObject *);
	static PyObject *py_ergo_tracepr   (PyObject *, PyObject *);
	static PyObject *py_ergo_acc_stats (PyObject *, PyObject *);
	static PyObject *py_ergo_set       (PyObject *, PyObject *);
	static PyObject *py_ergo_setacts   (PyObject *, PyObject *);
	static PyObject *py_ergo_getacts   (PyObject *, PyObject *);
	static PyObject *py_ergo_pconn     (PyObject *, PyObject *);
	static PyObject *py_ergo_pdisconn  (PyObject *, PyObject *);
	static PyObject *py_ergo_penable   (PyObject *, PyObject *);
	static PyObject *py_ergo_pdisable  (PyObject *, PyObject *);
	static PyObject *py_ergo_pactive   (PyObject *, PyObject *);
	static PyObject *py_ergo_vobserve  (PyObject *, PyObject *);
	static PyObject *py_ergo_vignore   (PyObject *, PyObject *);
	static PyObject *py_ergo_vreset    (PyObject *, PyObject *);
	static PyObject *py_ergo_isdeclit  (PyObject *, PyObject *);
#endif
#ifdef WITH_GLUECARD30
	static PyObject *py_gluecard3_new       (PyObject *, PyObject *);
	static PyObject *py_gluecard3_set_start (PyObject *, PyObject *);
	static PyObject *py_gluecard3_add_cl    (PyObject *, PyObject *);
	static PyObject *py_gluecard3_add_am    (PyObject *, PyObject *);
	static PyObject *py_gluecard3_solve     (PyObject *, PyObject *);
	static PyObject *py_gluecard3_solve_lim (PyObject *, PyObject *);
	static PyObject *py_gluecard3_propagate (PyObject *, PyObject *);
	static PyObject *py_gluecard3_setphases (PyObject *, PyObject *);
	static PyObject *py_gluecard3_setacts   (PyObject *, PyObject *);
	static PyObject *py_gluecard3_getacts   (PyObject *, PyObject *);
	static PyObject *py_gluecard3_cbudget   (PyObject *, PyObject *);
	static PyObject *py_gluecard3_pbudget   (PyObject *, PyObject *);
	static PyObject *py_gluecard3_interrupt (PyObject *, PyObject *);
	static PyObject *py_gluecard3_clearint  (PyObject *, PyObject *);
	static PyObject *py_gluecard3_setincr   (PyObject *, PyObject *);
	static PyObject *py_gluecard3_tracepr   (PyObject *, PyObject *);
	static PyObject *py_gluecard3_core      (PyObject *, PyObject *);
	static PyObject *py_gluecard3_model     (PyObject *, PyObject *);
	static PyObject *py_gluecard3_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_gluecard3_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_gluecard3_del       (PyObject *, PyObject *);
	static PyObject *py_gluecard3_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_GLUECARD41
	static PyObject *py_gluecard41_new       (PyObject *, PyObject *);
	static PyObject *py_gluecard41_set_start (PyObject *, PyObject *);
	static PyObject *py_gluecard41_add_cl    (PyObject *, PyObject *);
	static PyObject *py_gluecard41_add_am    (PyObject *, PyObject *);
	static PyObject *py_gluecard41_solve     (PyObject *, PyObject *);
	static PyObject *py_gluecard41_solve_lim (PyObject *, PyObject *);
	static PyObject *py_gluecard41_propagate (PyObject *, PyObject *);
	static PyObject *py_gluecard41_setphases (PyObject *, PyObject *);
	static PyObject *py_gluecard41_setacts   (PyObject *, PyObject *);
	static PyObject *py_gluecard41_getacts   (PyObject *, PyObject *);
	static PyObject *py_gluecard41_cbudget   (PyObject *, PyObject *);
	static PyObject *py_gluecard41_pbudget   (PyObject *, PyObject *);
	static PyObject *py_gluecard41_interrupt (PyObject *, PyObject *);
	static PyObject *py_gluecard41_clearint  (PyObject *, PyObject *);
	static PyObject *py_gluecard41_setincr   (PyObject *, PyObject *);
	static PyObject *py_gluecard41_tracepr   (PyObject *, PyObject *);
	static PyObject *py_gluecard41_core      (PyObject *, PyObject *);
	static PyObject *py_gluecard41_model     (PyObject *, PyObject *);
	static PyObject *py_gluecard41_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_gluecard41_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_gluecard41_del       (PyObject *, PyObject *);
	static PyObject *py_gluecard41_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_GLUCOSE30
	static PyObject *py_glucose3_new       (PyObject *, PyObject *);
	static PyObject *py_glucose3_set_start (PyObject *, PyObject *);
	static PyObject *py_glucose3_add_cl    (PyObject *, PyObject *);
	static PyObject *py_glucose3_solve     (PyObject *, PyObject *);
	static PyObject *py_glucose3_solve_lim (PyObject *, PyObject *);
	static PyObject *py_glucose3_propagate (PyObject *, PyObject *);
	static PyObject *py_glucose3_setphases (PyObject *, PyObject *);
	static PyObject *py_glucose3_setacts   (PyObject *, PyObject *);
	static PyObject *py_glucose3_getacts   (PyObject *, PyObject *);
	static PyObject *py_glucose3_cbudget   (PyObject *, PyObject *);
	static PyObject *py_glucose3_pbudget   (PyObject *, PyObject *);
	static PyObject *py_glucose3_interrupt (PyObject *, PyObject *);
	static PyObject *py_glucose3_clearint  (PyObject *, PyObject *);
	static PyObject *py_glucose3_setincr   (PyObject *, PyObject *);
	static PyObject *py_glucose3_tracepr   (PyObject *, PyObject *);
	static PyObject *py_glucose3_core      (PyObject *, PyObject *);
	static PyObject *py_glucose3_model     (PyObject *, PyObject *);
	static PyObject *py_glucose3_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_glucose3_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_glucose3_del       (PyObject *, PyObject *);
	static PyObject *py_glucose3_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_GLUCOSE41
	static PyObject *py_glucose41_new       (PyObject *, PyObject *);
	static PyObject *py_glucose41_set_start (PyObject *, PyObject *);
	static PyObject *py_glucose41_add_cl    (PyObject *, PyObject *);
	static PyObject *py_glucose41_solve     (PyObject *, PyObject *);
	static PyObject *py_glucose41_solve_lim (PyObject *, PyObject *);
	static PyObject *py_glucose41_propagate (PyObject *, PyObject *);
	static PyObject *py_glucose41_setphases (PyObject *, PyObject *);
	static PyObject *py_glucose41_setacts   (PyObject *, PyObject *);
	static PyObject *py_glucose41_getacts   (PyObject *, PyObject *);
	static PyObject *py_glucose41_cbudget   (PyObject *, PyObject *);
	static PyObject *py_glucose41_pbudget   (PyObject *, PyObject *);
	static PyObject *py_glucose41_interrupt (PyObject *, PyObject *);
	static PyObject *py_glucose41_clearint  (PyObject *, PyObject *);
	static PyObject *py_glucose41_setincr   (PyObject *, PyObject *);
	static PyObject *py_glucose41_tracepr   (PyObject *, PyObject *);
	static PyObject *py_glucose41_core      (PyObject *, PyObject *);
	static PyObject *py_glucose41_model     (PyObject *, PyObject *);
	static PyObject *py_glucose41_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_glucose41_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_glucose41_del       (PyObject *, PyObject *);
	static PyObject *py_glucose41_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_GLUCOSE421
	static PyObject *py_glucose421_new                   (PyObject *, PyObject *);
	static PyObject *py_glucose421_set_start             (PyObject *, PyObject *);
	static PyObject *py_glucose421_add_cl                (PyObject *, PyObject *);
	static PyObject *py_glucose421_solve                 (PyObject *, PyObject *);
	static PyObject *py_glucose421_solve_lim             (PyObject *, PyObject *);
	static PyObject *py_glucose421_propagate             (PyObject *, PyObject *);
	static PyObject *py_glucose421_setphases             (PyObject *, PyObject *);
	static PyObject *py_glucose421_setacts               (PyObject *, PyObject *);
	static PyObject *py_glucose421_getacts               (PyObject *, PyObject *);
	static PyObject *py_glucose421_cbudget               (PyObject *, PyObject *);
	static PyObject *py_glucose421_pbudget               (PyObject *, PyObject *);
	static PyObject *py_glucose421_interrupt             (PyObject *, PyObject *);
	static PyObject *py_glucose421_clearint              (PyObject *, PyObject *);
	static PyObject *py_glucose421_setincr               (PyObject *, PyObject *);
	static PyObject *py_glucose421_tracepr               (PyObject *, PyObject *);
	static PyObject *py_glucose421_core                  (PyObject *, PyObject *);
	static PyObject *py_glucose421_model                 (PyObject *, PyObject *);
	static PyObject *py_glucose421_nof_vars              (PyObject *, PyObject *);
	static PyObject *py_glucose421_nof_cls               (PyObject *, PyObject *);
	static PyObject *py_glucose421_del                   (PyObject *, PyObject *);
	static PyObject *py_glucose421_acc_stats             (PyObject *, PyObject *);
	static PyObject *py_glucose421_set_rnd_seed          (PyObject *, PyObject *);
	static PyObject *py_glucose421_set_rnd_freq          (PyObject *, PyObject *);
	static PyObject *py_glucose421_set_rnd_pol           (PyObject *, PyObject *);
	static PyObject *py_glucose421_set_rnd_init_act      (PyObject *, PyObject *);
	static PyObject *py_glucose421_set_rnd_first_descent (PyObject *, PyObject *);
#endif
#ifdef WITH_LINGELING
	static PyObject *py_lingeling_new       (PyObject *, PyObject *);
	static PyObject *py_lingeling_add_cl    (PyObject *, PyObject *);
	static PyObject *py_lingeling_solve     (PyObject *, PyObject *);
	static PyObject *py_lingeling_setphases (PyObject *, PyObject *);
	static PyObject *py_lingeling_tracepr   (PyObject *, PyObject *);
	static PyObject *py_lingeling_core      (PyObject *, PyObject *);
	static PyObject *py_lingeling_model     (PyObject *, PyObject *);
	static PyObject *py_lingeling_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_lingeling_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_lingeling_del       (PyObject *, PyObject *);
	static PyObject *py_lingeling_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_MAPLECHRONO
	static PyObject *py_maplechrono_new       (PyObject *, PyObject *);
	static PyObject *py_maplechrono_add_cl    (PyObject *, PyObject *);
	static PyObject *py_maplechrono_solve     (PyObject *, PyObject *);
	static PyObject *py_maplechrono_solve_lim (PyObject *, PyObject *);
	static PyObject *py_maplechrono_propagate (PyObject *, PyObject *);
	static PyObject *py_maplechrono_setphases (PyObject *, PyObject *);
	static PyObject *py_maplechrono_cbudget   (PyObject *, PyObject *);
	static PyObject *py_maplechrono_pbudget   (PyObject *, PyObject *);
	static PyObject *py_maplechrono_interrupt (PyObject *, PyObject *);
	static PyObject *py_maplechrono_clearint  (PyObject *, PyObject *);
	static PyObject *py_maplechrono_tracepr   (PyObject *, PyObject *);
	static PyObject *py_maplechrono_core      (PyObject *, PyObject *);
	static PyObject *py_maplechrono_model     (PyObject *, PyObject *);
	static PyObject *py_maplechrono_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_maplechrono_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_maplechrono_del       (PyObject *, PyObject *);
	static PyObject *py_maplechrono_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_MAPLECM
	static PyObject *py_maplecm_new       (PyObject *, PyObject *);
	static PyObject *py_maplecm_set_start (PyObject *, PyObject *);
	static PyObject *py_maplecm_add_cl    (PyObject *, PyObject *);
	static PyObject *py_maplecm_solve     (PyObject *, PyObject *);
	static PyObject *py_maplecm_solve_lim (PyObject *, PyObject *);
	static PyObject *py_maplecm_propagate (PyObject *, PyObject *);
	static PyObject *py_maplecm_setphases (PyObject *, PyObject *);
	static PyObject *py_maplecm_cbudget   (PyObject *, PyObject *);
	static PyObject *py_maplecm_pbudget   (PyObject *, PyObject *);
	static PyObject *py_maplecm_interrupt (PyObject *, PyObject *);
	static PyObject *py_maplecm_clearint  (PyObject *, PyObject *);
	static PyObject *py_maplecm_tracepr   (PyObject *, PyObject *);
	static PyObject *py_maplecm_core      (PyObject *, PyObject *);
	static PyObject *py_maplecm_model     (PyObject *, PyObject *);
	static PyObject *py_maplecm_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_maplecm_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_maplecm_del       (PyObject *, PyObject *);
	static PyObject *py_maplecm_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_MAPLESAT
	static PyObject *py_maplesat_new       (PyObject *, PyObject *);
	static PyObject *py_maplesat_set_start (PyObject *, PyObject *);
	static PyObject *py_maplesat_add_cl    (PyObject *, PyObject *);
	static PyObject *py_maplesat_solve     (PyObject *, PyObject *);
	static PyObject *py_maplesat_solve_lim (PyObject *, PyObject *);
	static PyObject *py_maplesat_propagate (PyObject *, PyObject *);
	static PyObject *py_maplesat_setphases (PyObject *, PyObject *);
	static PyObject *py_maplesat_cbudget   (PyObject *, PyObject *);
	static PyObject *py_maplesat_pbudget   (PyObject *, PyObject *);
	static PyObject *py_maplesat_interrupt (PyObject *, PyObject *);
	static PyObject *py_maplesat_clearint  (PyObject *, PyObject *);
	static PyObject *py_maplesat_tracepr   (PyObject *, PyObject *);
	static PyObject *py_maplesat_core      (PyObject *, PyObject *);
	static PyObject *py_maplesat_model     (PyObject *, PyObject *);
	static PyObject *py_maplesat_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_maplesat_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_maplesat_del       (PyObject *, PyObject *);
	static PyObject *py_maplesat_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_MERGESAT3
	static PyObject *py_mergesat3_new       (PyObject *, PyObject *);
	static PyObject *py_mergesat3_add_cl    (PyObject *, PyObject *);
	static PyObject *py_mergesat3_solve     (PyObject *, PyObject *);
	static PyObject *py_mergesat3_solve_lim (PyObject *, PyObject *);
	static PyObject *py_mergesat3_propagate (PyObject *, PyObject *);
	static PyObject *py_mergesat3_setphases (PyObject *, PyObject *);
	static PyObject *py_mergesat3_cbudget   (PyObject *, PyObject *);
	static PyObject *py_mergesat3_pbudget   (PyObject *, PyObject *);
	static PyObject *py_mergesat3_interrupt (PyObject *, PyObject *);
	static PyObject *py_mergesat3_clearint  (PyObject *, PyObject *);
	static PyObject *py_mergesat3_core      (PyObject *, PyObject *);
	static PyObject *py_mergesat3_model     (PyObject *, PyObject *);
	static PyObject *py_mergesat3_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_mergesat3_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_mergesat3_del       (PyObject *, PyObject *);
	static PyObject *py_mergesat3_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_MINICARD
	static PyObject *py_minicard_new       (PyObject *, PyObject *);
	static PyObject *py_minicard_set_start (PyObject *, PyObject *);
	static PyObject *py_minicard_add_cl    (PyObject *, PyObject *);
	static PyObject *py_minicard_add_am    (PyObject *, PyObject *);
	static PyObject *py_minicard_solve     (PyObject *, PyObject *);
	static PyObject *py_minicard_solve_lim (PyObject *, PyObject *);
	static PyObject *py_minicard_propagate (PyObject *, PyObject *);
	static PyObject *py_minicard_setphases (PyObject *, PyObject *);
	static PyObject *py_minicard_setacts   (PyObject *, PyObject *);
	static PyObject *py_minicard_getacts   (PyObject *, PyObject *);
	static PyObject *py_minicard_cbudget   (PyObject *, PyObject *);
	static PyObject *py_minicard_pbudget   (PyObject *, PyObject *);
	static PyObject *py_minicard_interrupt (PyObject *, PyObject *);
	static PyObject *py_minicard_clearint  (PyObject *, PyObject *);
	static PyObject *py_minicard_core      (PyObject *, PyObject *);
	static PyObject *py_minicard_model     (PyObject *, PyObject *);
	static PyObject *py_minicard_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_minicard_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_minicard_del       (PyObject *, PyObject *);
	static PyObject *py_minicard_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_MINISAT22
	static PyObject *py_minisat22_new       (PyObject *, PyObject *);
	static PyObject *py_minisat22_set_start (PyObject *, PyObject *);
	static PyObject *py_minisat22_add_cl    (PyObject *, PyObject *);
	static PyObject *py_minisat22_solve     (PyObject *, PyObject *);
	static PyObject *py_minisat22_solve_lim (PyObject *, PyObject *);
	static PyObject *py_minisat22_propagate (PyObject *, PyObject *);
	static PyObject *py_minisat22_setphases (PyObject *, PyObject *);
	static PyObject *py_minisat22_setacts   (PyObject *, PyObject *);
	static PyObject *py_minisat22_getacts   (PyObject *, PyObject *);
	static PyObject *py_minisat22_cbudget   (PyObject *, PyObject *);
	static PyObject *py_minisat22_pbudget   (PyObject *, PyObject *);
	static PyObject *py_minisat22_interrupt (PyObject *, PyObject *);
	static PyObject *py_minisat22_clearint  (PyObject *, PyObject *);
	static PyObject *py_minisat22_core      (PyObject *, PyObject *);
	static PyObject *py_minisat22_model     (PyObject *, PyObject *);
	static PyObject *py_minisat22_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_minisat22_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_minisat22_del       (PyObject *, PyObject *);
	static PyObject *py_minisat22_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_MINISATGH
	static PyObject *py_minisatgh_new       (PyObject *, PyObject *);
	static PyObject *py_minisatgh_set_start (PyObject *, PyObject *);
	static PyObject *py_minisatgh_add_cl    (PyObject *, PyObject *);
	static PyObject *py_minisatgh_solve     (PyObject *, PyObject *);
	static PyObject *py_minisatgh_solve_lim (PyObject *, PyObject *);
	static PyObject *py_minisatgh_propagate (PyObject *, PyObject *);
	static PyObject *py_minisatgh_setphases (PyObject *, PyObject *);
	static PyObject *py_minisatgh_setacts   (PyObject *, PyObject *);
	static PyObject *py_minisatgh_getacts   (PyObject *, PyObject *);
	static PyObject *py_minisatgh_cbudget   (PyObject *, PyObject *);
	static PyObject *py_minisatgh_pbudget   (PyObject *, PyObject *);
	static PyObject *py_minisatgh_interrupt (PyObject *, PyObject *);
	static PyObject *py_minisatgh_clearint  (PyObject *, PyObject *);
	static PyObject *py_minisatgh_core      (PyObject *, PyObject *);
	static PyObject *py_minisatgh_model     (PyObject *, PyObject *);
	static PyObject *py_minisatgh_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_minisatgh_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_minisatgh_del       (PyObject *, PyObject *);
	static PyObject *py_minisatgh_acc_stats (PyObject *, PyObject *);
#endif
#ifdef WITH_MINISATEP
	static PyObject *py_minisatep_new       (PyObject *, PyObject *);
	static PyObject *py_minisatep_set_start (PyObject *, PyObject *);
	static PyObject *py_minisatep_add_cl    (PyObject *, PyObject *);
	static PyObject *py_minisatep_solve     (PyObject *, PyObject *);
	static PyObject *py_minisatep_solve_lim (PyObject *, PyObject *);
	static PyObject *py_minisatep_propagate (PyObject *, PyObject *);
	static PyObject *py_minisatep_setphases (PyObject *, PyObject *);
	static PyObject *py_minisatep_setacts   (PyObject *, PyObject *);
	static PyObject *py_minisatep_getacts   (PyObject *, PyObject *);
	static PyObject *py_minisatep_cbudget   (PyObject *, PyObject *);
	static PyObject *py_minisatep_pbudget   (PyObject *, PyObject *);
	static PyObject *py_minisatep_interrupt (PyObject *, PyObject *);
	static PyObject *py_minisatep_clearint  (PyObject *, PyObject *);
	static PyObject *py_minisatep_core      (PyObject *, PyObject *);
	static PyObject *py_minisatep_model     (PyObject *, PyObject *);
	static PyObject *py_minisatep_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_minisatep_nof_cls   (PyObject *, PyObject *);
	static PyObject *py_minisatep_del       (PyObject *, PyObject *);
	static PyObject *py_minisatep_acc_stats (PyObject *, PyObject *);
	static PyObject *py_minisatep_pconn     (PyObject *, PyObject *);
	static PyObject *py_minisatep_pdisconn  (PyObject *, PyObject *);
	static PyObject *py_minisatep_penable   (PyObject *, PyObject *);
	static PyObject *py_minisatep_pdisable  (PyObject *, PyObject *);
	static PyObject *py_minisatep_pactive   (PyObject *, PyObject *);
	static PyObject *py_minisatep_vobserve  (PyObject *, PyObject *);
	static PyObject *py_minisatep_vignore   (PyObject *, PyObject *);
	static PyObject *py_minisatep_vreset    (PyObject *, PyObject *);
	static PyObject *py_minisatep_isdeclit  (PyObject *, PyObject *);
#endif
#ifdef WITH_KISSAT404
	static PyObject *py_kissat404_new       (PyObject *, PyObject *);
	static PyObject *py_kissat404_add_cl    (PyObject *, PyObject *);
	static PyObject *py_kissat404_solve     (PyObject *, PyObject *);
	static PyObject *py_kissat404_solve_lim (PyObject *, PyObject *);
	static PyObject *py_kissat404_cbudget   (PyObject *, PyObject *);
	static PyObject *py_kissat404_dbudget   (PyObject *, PyObject *);
	static PyObject *py_kissat404_model     (PyObject *, PyObject *);
	static PyObject *py_kissat404_nof_vars  (PyObject *, PyObject *);
	static PyObject *py_kissat404_del       (PyObject *, PyObject *);
#endif
}

// module specification
//=============================================================================
static PyMethodDef module_methods[] = {
	{ "flushpr", py_flushpr, METH_VARARGS, flushpr_docstring }, // solver-independent
#ifdef WITH_CADICAL103
	{ "cadical103_new",       py_cadical103_new,       METH_VARARGS,      new_docstring },
	{ "cadical103_add_cl",    py_cadical103_add_cl,    METH_VARARGS,    addcl_docstring },
	{ "cadical103_solve",     py_cadical103_solve,     METH_VARARGS,    solve_docstring },
	{ "cadical103_solve_lim", py_cadical103_solve_lim, METH_VARARGS,      lim_docstring },
	{ "cadical103_cbudget",   py_cadical103_cbudget,   METH_VARARGS,  cbudget_docstring },
	{ "cadical103_dbudget",   py_cadical103_dbudget,   METH_VARARGS,  dbudget_docstring },
	{ "cadical103_tracepr",   py_cadical103_tracepr,   METH_VARARGS,  tracepr_docstring },
	{ "cadical103_core",      py_cadical103_core,      METH_VARARGS,     core_docstring },
	{ "cadical103_model",     py_cadical103_model,     METH_VARARGS,    model_docstring },
	{ "cadical103_nof_vars",  py_cadical103_nof_vars,  METH_VARARGS,    nvars_docstring },
	{ "cadical103_nof_cls",   py_cadical103_nof_cls,   METH_VARARGS,     ncls_docstring },
	{ "cadical103_del",       py_cadical103_del,       METH_VARARGS,      del_docstring },
	{ "cadical103_acc_stats", py_cadical103_acc_stats, METH_VARARGS, acc_stat_docstring },
#endif
#ifdef WITH_CADICAL153
	{ "cadical153_new",       py_cadical153_new,       METH_VARARGS,      new_docstring },
	{ "cadical153_set",       py_cadical153_set,       METH_VARARGS,      set_docstring },
	{ "cadical153_add_cl",    py_cadical153_add_cl,    METH_VARARGS,    addcl_docstring },
	{ "cadical153_solve",     py_cadical153_solve,     METH_VARARGS,    solve_docstring },
	{ "cadical153_solve_lim", py_cadical153_solve_lim, METH_VARARGS,      lim_docstring },
	{ "cadical153_propagate", py_cadical153_propagate, METH_VARARGS,     prop_docstring },
	{ "cadical153_setphases", py_cadical153_setphases, METH_VARARGS,   phases_docstring },
	{ "cadical153_cbudget",   py_cadical153_cbudget,   METH_VARARGS,  cbudget_docstring },
	{ "cadical153_dbudget",   py_cadical153_dbudget,   METH_VARARGS,  dbudget_docstring },
	{ "cadical153_process",   py_cadical153_process,   METH_VARARGS,  process_docstring },
	{ "cadical153_restore",   py_cadical153_restore,   METH_VARARGS,  restore_docstring },
	{ "cadical153_tracepr",   py_cadical153_tracepr,   METH_VARARGS,  tracepr_docstring },
	{ "cadical153_core",      py_cadical153_core,      METH_VARARGS,     core_docstring },
	{ "cadical153_model",     py_cadical153_model,     METH_VARARGS,    model_docstring },
	{ "cadical153_nof_vars",  py_cadical153_nof_vars,  METH_VARARGS,    nvars_docstring },
	{ "cadical153_nof_cls",   py_cadical153_nof_cls,   METH_VARARGS,     ncls_docstring },
	{ "cadical153_del",       py_cadical153_del,       METH_VARARGS,      del_docstring },
	{ "cadical153_acc_stats", py_cadical153_acc_stats, METH_VARARGS, acc_stat_docstring },
#endif
#ifdef WITH_CADICAL195
	{ "cadical195_new",       py_cadical195_new,       METH_VARARGS,      new_docstring },
	{ "cadical195_set",       py_cadical195_set,       METH_VARARGS,      set_docstring },
	{ "cadical195_add_cl",    py_cadical195_add_cl,    METH_VARARGS,    addcl_docstring },
	{ "cadical195_solve",     py_cadical195_solve,     METH_VARARGS,    solve_docstring },
	{ "cadical195_solve_lim", py_cadical195_solve_lim, METH_VARARGS,      lim_docstring },
	{ "cadical195_propagate", py_cadical195_propagate, METH_VARARGS,     prop_docstring },
	{ "cadical195_setphases", py_cadical195_setphases, METH_VARARGS,   phases_docstring },
	{ "cadical195_cbudget",   py_cadical195_cbudget,   METH_VARARGS,  cbudget_docstring },
	{ "cadical195_dbudget",   py_cadical195_dbudget,   METH_VARARGS,  dbudget_docstring },
	{ "cadical195_process",   py_cadical195_process,   METH_VARARGS,  process_docstring },
	{ "cadical195_restore",   py_cadical195_restore,   METH_VARARGS,  restore_docstring },
	{ "cadical195_tracepr",   py_cadical195_tracepr,   METH_VARARGS,  tracepr_docstring },
	{ "cadical195_core",      py_cadical195_core,      METH_VARARGS,     core_docstring },
	{ "cadical195_model",     py_cadical195_model,     METH_VARARGS,    model_docstring },
	{ "cadical195_nof_vars",  py_cadical195_nof_vars,  METH_VARARGS,    nvars_docstring },
	{ "cadical195_nof_cls",   py_cadical195_nof_cls,   METH_VARARGS,     ncls_docstring },
	{ "cadical195_del",       py_cadical195_del,       METH_VARARGS,      del_docstring },
	{ "cadical195_acc_stats", py_cadical195_acc_stats, METH_VARARGS, acc_stat_docstring },
	{ "cadical195_pconn",     py_cadical195_pconn,     METH_VARARGS,    pconn_docstring },
	{ "cadical195_pdisconn",  py_cadical195_pdisconn,  METH_VARARGS, pdisconn_docstring },
	{ "cadical195_penable",   py_cadical195_penable,   METH_VARARGS,  penable_docstring },
	{ "cadical195_pdisable",  py_cadical195_pdisable,  METH_VARARGS, pdisable_docstring },
	{ "cadical195_pactive",   py_cadical195_pactive,   METH_VARARGS,  pactive_docstring },
	{ "cadical195_vobserve",  py_cadical195_vobserve,  METH_VARARGS, vobserve_docstring },
	{ "cadical195_vignore",   py_cadical195_vignore,   METH_VARARGS,  vignore_docstring },
	{ "cadical195_vreset",    py_cadical195_vreset,    METH_VARARGS,   vreset_docstring },
	{ "cadical195_isdeclit",  py_cadical195_isdeclit,  METH_VARARGS, isdeclit_docstring },
#endif
#ifdef WITH_CADICAL300
	{ "cadical300_new",       py_cadical300_new,       METH_VARARGS,      new_docstring },
	{ "cadical300_set",       py_cadical300_set,       METH_VARARGS,      set_docstring },
	{ "cadical300_add_cl",    py_cadical300_add_cl,    METH_VARARGS,    addcl_docstring },
	{ "cadical300_solve",     py_cadical300_solve,     METH_VARARGS,    solve_docstring },
	{ "cadical300_solve_lim", py_cadical300_solve_lim, METH_VARARGS,      lim_docstring },
	{ "cadical300_propagate", py_cadical300_propagate, METH_VARARGS,     prop_docstring },
	{ "cadical300_setphases", py_cadical300_setphases, METH_VARARGS,   phases_docstring },
	{ "cadical300_cbudget",   py_cadical300_cbudget,   METH_VARARGS,  cbudget_docstring },
	{ "cadical300_dbudget",   py_cadical300_dbudget,   METH_VARARGS,  dbudget_docstring },
	{ "cadical300_process",   py_cadical300_process,   METH_VARARGS,  process_docstring },
	{ "cadical300_restore",   py_cadical300_restore,   METH_VARARGS,  restore_docstring },
	{ "cadical300_flipbits",  py_cadical300_flipbits,  METH_VARARGS,    flipb_docstring },
	{ "cadical300_tracepr",   py_cadical300_tracepr,   METH_VARARGS,  tracepr_docstring },
	{ "cadical300_core",      py_cadical300_core,      METH_VARARGS,     core_docstring },
	{ "cadical300_model",     py_cadical300_model,     METH_VARARGS,    model_docstring },
	{ "cadical300_dec_vars",  py_cadical300_dec_vars,  METH_VARARGS,    dvars_docstring },
	{ "cadical300_nof_vars",  py_cadical300_nof_vars,  METH_VARARGS,    nvars_docstring },
	{ "cadical300_nof_cls",   py_cadical300_nof_cls,   METH_VARARGS,     ncls_docstring },
	{ "cadical300_del",       py_cadical300_del,       METH_VARARGS,      del_docstring },
	{ "cadical300_acc_stats", py_cadical300_acc_stats, METH_VARARGS, acc_stat_docstring },
	{ "cadical300_pconn",     py_cadical300_pconn,     METH_VARARGS,    pconn_docstring },
	{ "cadical300_pdisconn",  py_cadical300_pdisconn,  METH_VARARGS, pdisconn_docstring },
	{ "cadical300_penable",   py_cadical300_penable,   METH_VARARGS,  penable_docstring },
	{ "cadical300_pdisable",  py_cadical300_pdisable,  METH_VARARGS, pdisable_docstring },
	{ "cadical300_pactive",   py_cadical300_pactive,   METH_VARARGS,  pactive_docstring },
	{ "cadical300_vobserve",  py_cadical300_vobserve,  METH_VARARGS, vobserve_docstring },
	{ "cadical300_vignore",   py_cadical300_vignore,   METH_VARARGS,  vignore_docstring },
	{ "cadical300_vreset",    py_cadical300_vreset,    METH_VARARGS,   vreset_docstring },
	{ "cadical300_isdeclit",  py_cadical300_isdeclit,  METH_VARARGS, isdeclit_docstring },
#endif
#ifdef WITH_ERGO
	{ "ergo_new",         py_ergo_new,       METH_VARARGS,       new_docstring },
	{ "ergo_set_start",   py_ergo_set_start, METH_VARARGS,  setstart_docstring },
	{ "ergo_add_cl",      py_ergo_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "ergo_solve",       py_ergo_solve,     METH_VARARGS,     solve_docstring },
	{ "ergo_solve_lim",   py_ergo_solve_lim, METH_VARARGS,       lim_docstring },
	{ "ergo_propagate",   py_ergo_propagate, METH_VARARGS,      prop_docstring },
	{ "ergo_apply_jw",    py_ergo_apply_jw,  METH_VARARGS,   applyjw_docstring },
	{ "ergo_setphases",   py_ergo_setphases, METH_VARARGS,    phases_docstring },
	{ "ergo_cbudget",     py_ergo_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "ergo_pbudget",     py_ergo_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "ergo_interrupt",   py_ergo_interrupt, METH_VARARGS, interrupt_docstring },
	{ "ergo_clearint",    py_ergo_clearint,  METH_VARARGS,  clearint_docstring },
	{ "ergo_core",        py_ergo_core,      METH_VARARGS,      core_docstring },
	{ "ergo_model",       py_ergo_model,     METH_VARARGS,     model_docstring },
	{ "ergo_nof_vars",    py_ergo_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "ergo_nof_cls",     py_ergo_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "ergo_del",         py_ergo_del,       METH_VARARGS,       del_docstring },
	{ "ergo_tracepr",     py_ergo_tracepr,   METH_VARARGS,   tracepr_docstring },
	{ "ergo_acc_stats",   py_ergo_acc_stats, METH_VARARGS,  acc_stat_docstring },
	{ "ergo_set",         py_ergo_set,       METH_VARARGS,       set_docstring },
	{ "ergo_setacts",     py_ergo_setacts,   METH_VARARGS,   setacts_docstring },
	{ "ergo_getacts",     py_ergo_getacts,   METH_VARARGS,   getacts_docstring },
	{ "ergo_pconn",       py_ergo_pconn,     METH_VARARGS,     pconn_docstring },
	{ "ergo_pdisconn",    py_ergo_pdisconn,  METH_VARARGS,  pdisconn_docstring },
	{ "ergo_penable",     py_ergo_penable,   METH_VARARGS,   penable_docstring },
	{ "ergo_pdisable",    py_ergo_pdisable,  METH_VARARGS,  pdisable_docstring },
	{ "ergo_pactive",     py_ergo_pactive,   METH_VARARGS,   pactive_docstring },
	{ "ergo_vobserve",    py_ergo_vobserve,  METH_VARARGS,  vobserve_docstring },
	{ "ergo_vignore",     py_ergo_vignore,   METH_VARARGS,   vignore_docstring },
	{ "ergo_vreset",      py_ergo_vreset,    METH_VARARGS,    vreset_docstring },
	{ "ergo_isdeclit",    py_ergo_isdeclit,  METH_VARARGS,  isdeclit_docstring },
#endif
#ifdef WITH_GLUECARD30
	{ "gluecard3_new",       py_gluecard3_new,       METH_VARARGS,       new_docstring },
	{ "gluecard3_set_start", py_gluecard3_set_start, METH_VARARGS,  setstart_docstring },
	{ "gluecard3_add_cl",    py_gluecard3_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "gluecard3_add_am",    py_gluecard3_add_am,    METH_VARARGS,     addam_docstring },
	{ "gluecard3_solve",     py_gluecard3_solve,     METH_VARARGS,     solve_docstring },
	{ "gluecard3_solve_lim", py_gluecard3_solve_lim, METH_VARARGS,       lim_docstring },
	{ "gluecard3_propagate", py_gluecard3_propagate, METH_VARARGS,      prop_docstring },
	{ "gluecard3_setphases", py_gluecard3_setphases, METH_VARARGS,    phases_docstring },
	{ "gluecard3_setacts",   py_gluecard3_setacts,   METH_VARARGS,   setacts_docstring },
	{ "gluecard3_getacts",   py_gluecard3_getacts,   METH_VARARGS,   getacts_docstring },
	{ "gluecard3_cbudget",   py_gluecard3_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "gluecard3_pbudget",   py_gluecard3_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "gluecard3_interrupt", py_gluecard3_interrupt, METH_VARARGS, interrupt_docstring },
	{ "gluecard3_clearint",  py_gluecard3_clearint,  METH_VARARGS,  clearint_docstring },
	{ "gluecard3_setincr",   py_gluecard3_setincr,   METH_VARARGS,   setincr_docstring },
	{ "gluecard3_tracepr",   py_gluecard3_tracepr,   METH_VARARGS,   tracepr_docstring },
	{ "gluecard3_core",      py_gluecard3_core,      METH_VARARGS,      core_docstring },
	{ "gluecard3_model",     py_gluecard3_model,     METH_VARARGS,     model_docstring },
	{ "gluecard3_nof_vars",  py_gluecard3_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "gluecard3_nof_cls",   py_gluecard3_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "gluecard3_del",       py_gluecard3_del,       METH_VARARGS,       del_docstring },
	{ "gluecard3_acc_stats", py_gluecard3_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_GLUECARD41
	{ "gluecard41_new",       py_gluecard41_new,       METH_VARARGS,       new_docstring },
	{ "gluecard41_set_start", py_gluecard41_set_start, METH_VARARGS,  setstart_docstring },
	{ "gluecard41_add_cl",    py_gluecard41_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "gluecard41_add_am",    py_gluecard41_add_am,    METH_VARARGS,     addam_docstring },
	{ "gluecard41_solve",     py_gluecard41_solve,     METH_VARARGS,     solve_docstring },
	{ "gluecard41_solve_lim", py_gluecard41_solve_lim, METH_VARARGS,       lim_docstring },
	{ "gluecard41_propagate", py_gluecard41_propagate, METH_VARARGS,      prop_docstring },
	{ "gluecard41_setphases", py_gluecard41_setphases, METH_VARARGS,    phases_docstring },
	{ "gluecard41_setacts",   py_gluecard41_setacts,   METH_VARARGS,   setacts_docstring },
	{ "gluecard41_getacts",   py_gluecard41_getacts,   METH_VARARGS,   getacts_docstring },
	{ "gluecard41_cbudget",   py_gluecard41_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "gluecard41_pbudget",   py_gluecard41_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "gluecard41_interrupt", py_gluecard41_interrupt, METH_VARARGS, interrupt_docstring },
	{ "gluecard41_clearint",  py_gluecard41_clearint,  METH_VARARGS,  clearint_docstring },
	{ "gluecard41_setincr",   py_gluecard41_setincr,   METH_VARARGS,   setincr_docstring },
	{ "gluecard41_tracepr",   py_gluecard41_tracepr,   METH_VARARGS,   tracepr_docstring },
	{ "gluecard41_core",      py_gluecard41_core,      METH_VARARGS,      core_docstring },
	{ "gluecard41_model",     py_gluecard41_model,     METH_VARARGS,     model_docstring },
	{ "gluecard41_nof_vars",  py_gluecard41_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "gluecard41_nof_cls",   py_gluecard41_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "gluecard41_del",       py_gluecard41_del,       METH_VARARGS,       del_docstring },
	{ "gluecard41_acc_stats", py_gluecard41_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_GLUCOSE30
	{ "glucose3_new",       py_glucose3_new,       METH_VARARGS,       new_docstring },
	{ "glucose3_set_start", py_glucose3_set_start, METH_VARARGS,  setstart_docstring },
	{ "glucose3_add_cl",    py_glucose3_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "glucose3_solve",     py_glucose3_solve,     METH_VARARGS,     solve_docstring },
	{ "glucose3_solve_lim", py_glucose3_solve_lim, METH_VARARGS,       lim_docstring },
	{ "glucose3_propagate", py_glucose3_propagate, METH_VARARGS,      prop_docstring },
	{ "glucose3_setphases", py_glucose3_setphases, METH_VARARGS,    phases_docstring },
	{ "glucose3_setacts",   py_glucose3_setacts,   METH_VARARGS,   setacts_docstring },
	{ "glucose3_getacts",   py_glucose3_getacts,   METH_VARARGS,   getacts_docstring },
	{ "glucose3_cbudget",   py_glucose3_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "glucose3_pbudget",   py_glucose3_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "glucose3_interrupt", py_glucose3_interrupt, METH_VARARGS, interrupt_docstring },
	{ "glucose3_clearint",  py_glucose3_clearint,  METH_VARARGS,  clearint_docstring },
	{ "glucose3_setincr",   py_glucose3_setincr,   METH_VARARGS,   setincr_docstring },
	{ "glucose3_tracepr",   py_glucose3_tracepr,   METH_VARARGS,   tracepr_docstring },
	{ "glucose3_core",      py_glucose3_core,      METH_VARARGS,      core_docstring },
	{ "glucose3_model",     py_glucose3_model,     METH_VARARGS,     model_docstring },
	{ "glucose3_nof_vars",  py_glucose3_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "glucose3_nof_cls",   py_glucose3_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "glucose3_del",       py_glucose3_del,       METH_VARARGS,       del_docstring },
	{ "glucose3_acc_stats", py_glucose3_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_GLUCOSE41
	{ "glucose41_new",       py_glucose41_new,       METH_VARARGS,       new_docstring },
	{ "glucose41_set_start", py_glucose41_set_start, METH_VARARGS,  setstart_docstring },
	{ "glucose41_add_cl",    py_glucose41_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "glucose41_solve",     py_glucose41_solve,     METH_VARARGS,     solve_docstring },
	{ "glucose41_solve_lim", py_glucose41_solve_lim, METH_VARARGS,       lim_docstring },
	{ "glucose41_propagate", py_glucose41_propagate, METH_VARARGS,      prop_docstring },
	{ "glucose41_setphases", py_glucose41_setphases, METH_VARARGS,    phases_docstring },
	{ "glucose41_setacts",   py_glucose41_setacts,   METH_VARARGS,   setacts_docstring },
	{ "glucose41_getacts",   py_glucose41_getacts,   METH_VARARGS,   getacts_docstring },
	{ "glucose41_cbudget",   py_glucose41_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "glucose41_pbudget",   py_glucose41_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "glucose41_interrupt", py_glucose41_interrupt, METH_VARARGS, interrupt_docstring },
	{ "glucose41_clearint",  py_glucose41_clearint,  METH_VARARGS,  clearint_docstring },
	{ "glucose41_setincr",   py_glucose41_setincr,   METH_VARARGS,   setincr_docstring },
	{ "glucose41_tracepr",   py_glucose41_tracepr,   METH_VARARGS,   tracepr_docstring },
	{ "glucose41_core",      py_glucose41_core,      METH_VARARGS,      core_docstring },
	{ "glucose41_model",     py_glucose41_model,     METH_VARARGS,     model_docstring },
	{ "glucose41_nof_vars",  py_glucose41_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "glucose41_nof_cls",   py_glucose41_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "glucose41_del",       py_glucose41_del,       METH_VARARGS,       del_docstring },
	{ "glucose41_acc_stats", py_glucose41_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_GLUCOSE421
	{ "glucose421_new",                   py_glucose421_new,                   METH_VARARGS,                    new_docstring },
	{ "glucose421_set_start",             py_glucose421_set_start,             METH_VARARGS,               setstart_docstring },
	{ "glucose421_add_cl",                py_glucose421_add_cl,                METH_VARARGS,                  addcl_docstring },
	{ "glucose421_solve",                 py_glucose421_solve,                 METH_VARARGS,                  solve_docstring },
	{ "glucose421_solve_lim",             py_glucose421_solve_lim,             METH_VARARGS,                    lim_docstring },
	{ "glucose421_propagate",             py_glucose421_propagate,             METH_VARARGS,                   prop_docstring },
	{ "glucose421_setphases",             py_glucose421_setphases,             METH_VARARGS,                 phases_docstring },
	{ "glucose421_setacts",               py_glucose421_setacts,               METH_VARARGS,                setacts_docstring },
	{ "glucose421_getacts",               py_glucose421_getacts,               METH_VARARGS,                getacts_docstring },
	{ "glucose421_cbudget",               py_glucose421_cbudget,               METH_VARARGS,                cbudget_docstring },
	{ "glucose421_pbudget",               py_glucose421_pbudget,               METH_VARARGS,                pbudget_docstring },
	{ "glucose421_interrupt",             py_glucose421_interrupt,             METH_VARARGS,              interrupt_docstring },
	{ "glucose421_clearint",              py_glucose421_clearint,              METH_VARARGS,               clearint_docstring },
	{ "glucose421_setincr",               py_glucose421_setincr,               METH_VARARGS,                setincr_docstring },
	{ "glucose421_tracepr",               py_glucose421_tracepr,               METH_VARARGS,                tracepr_docstring },
	{ "glucose421_core",                  py_glucose421_core,                  METH_VARARGS,                   core_docstring },
	{ "glucose421_model",                 py_glucose421_model,                 METH_VARARGS,                  model_docstring },
	{ "glucose421_nof_vars",              py_glucose421_nof_vars,              METH_VARARGS,                  nvars_docstring },
	{ "glucose421_nof_cls",               py_glucose421_nof_cls,               METH_VARARGS,                   ncls_docstring },
	{ "glucose421_del",                   py_glucose421_del,                   METH_VARARGS,                    del_docstring },
	{ "glucose421_acc_stats",             py_glucose421_acc_stats,             METH_VARARGS,               acc_stat_docstring },
	{ "glucose421_set_rnd_seed",          py_glucose421_set_rnd_seed,          METH_VARARGS,           set_rnd_seed_docstring },
	{ "glucose421_set_rnd_freq",          py_glucose421_set_rnd_freq,          METH_VARARGS,           set_rnd_freq_docstring },
	{ "glucose421_set_rnd_pol",           py_glucose421_set_rnd_pol,           METH_VARARGS,            set_rnd_pol_docstring },
	{ "glucose421_set_rnd_init_act",      py_glucose421_set_rnd_init_act,      METH_VARARGS,       set_rnd_init_act_docstring },
	{ "glucose421_set_rnd_first_descent", py_glucose421_set_rnd_first_descent, METH_VARARGS,  set_rnd_first_descent_docstring },
#endif
#ifdef WITH_LINGELING
	{ "lingeling_new",       py_lingeling_new,       METH_VARARGS,      new_docstring },
	{ "lingeling_add_cl",    py_lingeling_add_cl,    METH_VARARGS,    addcl_docstring },
	{ "lingeling_solve",     py_lingeling_solve,     METH_VARARGS,    solve_docstring },
	{ "lingeling_setphases", py_lingeling_setphases, METH_VARARGS,   phases_docstring },
	{ "lingeling_tracepr",   py_lingeling_tracepr,   METH_VARARGS,  tracepr_docstring },
	{ "lingeling_core",      py_lingeling_core,      METH_VARARGS,     core_docstring },
	{ "lingeling_model",     py_lingeling_model,     METH_VARARGS,    model_docstring },
	{ "lingeling_nof_vars",  py_lingeling_nof_vars,  METH_VARARGS,    nvars_docstring },
	{ "lingeling_nof_cls",   py_lingeling_nof_cls,   METH_VARARGS,     ncls_docstring },
	{ "lingeling_del",       py_lingeling_del,       METH_VARARGS,      del_docstring },
	{ "lingeling_acc_stats", py_lingeling_acc_stats, METH_VARARGS, acc_stat_docstring },
#endif
#ifdef WITH_MAPLECHRONO
	{ "maplechrono_new",       py_maplechrono_new,       METH_VARARGS,       new_docstring },
	{ "maplechrono_add_cl",    py_maplechrono_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "maplechrono_solve",     py_maplechrono_solve,     METH_VARARGS,     solve_docstring },
	{ "maplechrono_solve_lim", py_maplechrono_solve_lim, METH_VARARGS,       lim_docstring },
	{ "maplechrono_propagate", py_maplechrono_propagate, METH_VARARGS,      prop_docstring },
	{ "maplechrono_setphases", py_maplechrono_setphases, METH_VARARGS,    phases_docstring },
	{ "maplechrono_cbudget",   py_maplechrono_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "maplechrono_pbudget",   py_maplechrono_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "maplechrono_interrupt", py_maplechrono_interrupt, METH_VARARGS, interrupt_docstring },
	{ "maplechrono_clearint",  py_maplechrono_clearint,  METH_VARARGS,  clearint_docstring },
	{ "maplechrono_tracepr",   py_maplechrono_tracepr,   METH_VARARGS,   tracepr_docstring },
	{ "maplechrono_core",      py_maplechrono_core,      METH_VARARGS,      core_docstring },
	{ "maplechrono_model",     py_maplechrono_model,     METH_VARARGS,     model_docstring },
	{ "maplechrono_nof_vars",  py_maplechrono_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "maplechrono_nof_cls",   py_maplechrono_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "maplechrono_del",       py_maplechrono_del,       METH_VARARGS,       del_docstring },
	{ "maplechrono_acc_stats", py_maplechrono_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_MAPLECM
	{ "maplecm_new",       py_maplecm_new,       METH_VARARGS,       new_docstring },
	{ "maplecm_set_start", py_maplecm_set_start, METH_VARARGS,  setstart_docstring },
	{ "maplecm_add_cl",    py_maplecm_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "maplecm_solve",     py_maplecm_solve,     METH_VARARGS,     solve_docstring },
	{ "maplecm_solve_lim", py_maplecm_solve_lim, METH_VARARGS,       lim_docstring },
	{ "maplecm_propagate", py_maplecm_propagate, METH_VARARGS,      prop_docstring },
	{ "maplecm_setphases", py_maplecm_setphases, METH_VARARGS,    phases_docstring },
	{ "maplecm_cbudget",   py_maplecm_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "maplecm_pbudget",   py_maplecm_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "maplecm_interrupt", py_maplecm_interrupt, METH_VARARGS, interrupt_docstring },
	{ "maplecm_clearint",  py_maplecm_clearint,  METH_VARARGS,  clearint_docstring },
	{ "maplecm_tracepr",   py_maplecm_tracepr,   METH_VARARGS,   tracepr_docstring },
	{ "maplecm_core",      py_maplecm_core,      METH_VARARGS,      core_docstring },
	{ "maplecm_model",     py_maplecm_model,     METH_VARARGS,     model_docstring },
	{ "maplecm_nof_vars",  py_maplecm_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "maplecm_nof_cls",   py_maplecm_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "maplecm_del",       py_maplecm_del,       METH_VARARGS,       del_docstring },
	{ "maplecm_acc_stats", py_maplecm_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_MAPLESAT
	{ "maplesat_new",       py_maplesat_new,       METH_VARARGS,       new_docstring },
	{ "maplesat_set_start", py_maplesat_set_start, METH_VARARGS,  setstart_docstring },
	{ "maplesat_add_cl",    py_maplesat_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "maplesat_solve",     py_maplesat_solve,     METH_VARARGS,     solve_docstring },
	{ "maplesat_solve_lim", py_maplesat_solve_lim, METH_VARARGS,       lim_docstring },
	{ "maplesat_propagate", py_maplesat_propagate, METH_VARARGS,      prop_docstring },
	{ "maplesat_setphases", py_maplesat_setphases, METH_VARARGS,    phases_docstring },
	{ "maplesat_cbudget",   py_maplesat_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "maplesat_pbudget",   py_maplesat_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "maplesat_interrupt", py_maplesat_interrupt, METH_VARARGS, interrupt_docstring },
	{ "maplesat_clearint",  py_maplesat_clearint,  METH_VARARGS,  clearint_docstring },
	{ "maplesat_tracepr",   py_maplesat_tracepr,   METH_VARARGS,   tracepr_docstring },
	{ "maplesat_core",      py_maplesat_core,      METH_VARARGS,      core_docstring },
	{ "maplesat_model",     py_maplesat_model,     METH_VARARGS,     model_docstring },
	{ "maplesat_nof_vars",  py_maplesat_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "maplesat_nof_cls",   py_maplesat_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "maplesat_del",       py_maplesat_del,       METH_VARARGS,       del_docstring },
	{ "maplesat_acc_stats", py_maplesat_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_MERGESAT3
	{ "mergesat3_new",       py_mergesat3_new,       METH_VARARGS,       new_docstring },
	{ "mergesat3_add_cl",    py_mergesat3_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "mergesat3_solve",     py_mergesat3_solve,     METH_VARARGS,     solve_docstring },
	{ "mergesat3_solve_lim", py_mergesat3_solve_lim, METH_VARARGS,       lim_docstring },
	{ "mergesat3_propagate", py_mergesat3_propagate, METH_VARARGS,      prop_docstring },
	{ "mergesat3_setphases", py_mergesat3_setphases, METH_VARARGS,    phases_docstring },
	{ "mergesat3_cbudget",   py_mergesat3_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "mergesat3_pbudget",   py_mergesat3_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "mergesat3_interrupt", py_mergesat3_interrupt, METH_VARARGS, interrupt_docstring },
	{ "mergesat3_clearint",  py_mergesat3_clearint,  METH_VARARGS,  clearint_docstring },
	{ "mergesat3_core",      py_mergesat3_core,      METH_VARARGS,      core_docstring },
	{ "mergesat3_model",     py_mergesat3_model,     METH_VARARGS,     model_docstring },
	{ "mergesat3_nof_vars",  py_mergesat3_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "mergesat3_nof_cls",   py_mergesat3_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "mergesat3_del",       py_mergesat3_del,       METH_VARARGS,       del_docstring },
	{ "mergesat3_acc_stats", py_mergesat3_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_MINICARD
	{ "minicard_new",       py_minicard_new,       METH_VARARGS,       new_docstring },
	{ "minicard_set_start", py_minicard_set_start, METH_VARARGS,  setstart_docstring },
	{ "minicard_add_cl",    py_minicard_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "minicard_solve",     py_minicard_solve,     METH_VARARGS,     solve_docstring },
	{ "minicard_solve_lim", py_minicard_solve_lim, METH_VARARGS,       lim_docstring },
	{ "minicard_propagate", py_minicard_propagate, METH_VARARGS,      prop_docstring },
	{ "minicard_setphases", py_minicard_setphases, METH_VARARGS,    phases_docstring },
	{ "minicard_setacts",   py_minicard_setacts,   METH_VARARGS,   setacts_docstring },
	{ "minicard_getacts",   py_minicard_getacts,   METH_VARARGS,   getacts_docstring },
	{ "minicard_cbudget",   py_minicard_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "minicard_pbudget",   py_minicard_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "minicard_interrupt", py_minicard_interrupt, METH_VARARGS, interrupt_docstring },
	{ "minicard_clearint",  py_minicard_clearint,  METH_VARARGS,  clearint_docstring },
	{ "minicard_core",      py_minicard_core,      METH_VARARGS,      core_docstring },
	{ "minicard_model",     py_minicard_model,     METH_VARARGS,     model_docstring },
	{ "minicard_nof_vars",  py_minicard_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "minicard_nof_cls",   py_minicard_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "minicard_del",       py_minicard_del,       METH_VARARGS,       del_docstring },
	{ "minicard_add_am",    py_minicard_add_am,    METH_VARARGS,     addam_docstring },
	{ "minicard_acc_stats", py_minicard_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_MINISAT22
	{ "minisat22_new",       py_minisat22_new,       METH_VARARGS,       new_docstring },
	{ "minisat22_set_start", py_minisat22_set_start, METH_VARARGS,  setstart_docstring },
	{ "minisat22_add_cl",    py_minisat22_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "minisat22_solve",     py_minisat22_solve,     METH_VARARGS,     solve_docstring },
	{ "minisat22_solve_lim", py_minisat22_solve_lim, METH_VARARGS,       lim_docstring },
	{ "minisat22_propagate", py_minisat22_propagate, METH_VARARGS,      prop_docstring },
	{ "minisat22_setphases", py_minisat22_setphases, METH_VARARGS,    phases_docstring },
	{ "minisat22_setacts",   py_minisat22_setacts,   METH_VARARGS,   setacts_docstring },
	{ "minisat22_getacts",   py_minisat22_getacts,   METH_VARARGS,   getacts_docstring },
	{ "minisat22_cbudget",   py_minisat22_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "minisat22_pbudget",   py_minisat22_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "minisat22_interrupt", py_minisat22_interrupt, METH_VARARGS, interrupt_docstring },
	{ "minisat22_clearint",  py_minisat22_clearint,  METH_VARARGS,  clearint_docstring },
	{ "minisat22_core",      py_minisat22_core,      METH_VARARGS,      core_docstring },
	{ "minisat22_model",     py_minisat22_model,     METH_VARARGS,     model_docstring },
	{ "minisat22_nof_vars",  py_minisat22_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "minisat22_nof_cls",   py_minisat22_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "minisat22_del",       py_minisat22_del,       METH_VARARGS,       del_docstring },
	{ "minisat22_acc_stats", py_minisat22_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_MINISATGH
	{ "minisatgh_new",       py_minisatgh_new,       METH_VARARGS,       new_docstring },
	{ "minisatgh_set_start", py_minisatgh_set_start, METH_VARARGS,  setstart_docstring },
	{ "minisatgh_add_cl",    py_minisatgh_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "minisatgh_solve",     py_minisatgh_solve,     METH_VARARGS,     solve_docstring },
	{ "minisatgh_solve_lim", py_minisatgh_solve_lim, METH_VARARGS,       lim_docstring },
	{ "minisatgh_propagate", py_minisatgh_propagate, METH_VARARGS,      prop_docstring },
	{ "minisatgh_setphases", py_minisatgh_setphases, METH_VARARGS,    phases_docstring },
	{ "minisatgh_setacts",   py_minisatgh_setacts,   METH_VARARGS,   setacts_docstring },
	{ "minisatgh_getacts",   py_minisatgh_getacts,   METH_VARARGS,   getacts_docstring },
	{ "minisatgh_cbudget",   py_minisatgh_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "minisatgh_pbudget",   py_minisatgh_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "minisatgh_interrupt", py_minisatgh_interrupt, METH_VARARGS, interrupt_docstring },
	{ "minisatgh_clearint",  py_minisatgh_clearint,  METH_VARARGS,  clearint_docstring },
	{ "minisatgh_core",      py_minisatgh_core,      METH_VARARGS,      core_docstring },
	{ "minisatgh_model",     py_minisatgh_model,     METH_VARARGS,     model_docstring },
	{ "minisatgh_nof_vars",  py_minisatgh_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "minisatgh_nof_cls",   py_minisatgh_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "minisatgh_del",       py_minisatgh_del,       METH_VARARGS,       del_docstring },
	{ "minisatgh_acc_stats", py_minisatgh_acc_stats, METH_VARARGS,  acc_stat_docstring },
#endif
#ifdef WITH_MINISATEP
	{ "minisatep_new",       py_minisatep_new,       METH_VARARGS,       new_docstring },
	{ "minisatep_set_start", py_minisatep_set_start, METH_VARARGS,  setstart_docstring },
	{ "minisatep_add_cl",    py_minisatep_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "minisatep_solve",     py_minisatep_solve,     METH_VARARGS,     solve_docstring },
	{ "minisatep_solve_lim", py_minisatep_solve_lim, METH_VARARGS,       lim_docstring },
	{ "minisatep_propagate", py_minisatep_propagate, METH_VARARGS,      prop_docstring },
	{ "minisatep_setphases", py_minisatep_setphases, METH_VARARGS,    phases_docstring },
	{ "minisatep_setacts",   py_minisatep_setacts,   METH_VARARGS,   setacts_docstring },
	{ "minisatep_getacts",   py_minisatep_getacts,   METH_VARARGS,   getacts_docstring },
	{ "minisatep_cbudget",   py_minisatep_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "minisatep_pbudget",   py_minisatep_pbudget,   METH_VARARGS,   pbudget_docstring },
	{ "minisatep_interrupt", py_minisatep_interrupt, METH_VARARGS, interrupt_docstring },
	{ "minisatep_clearint",  py_minisatep_clearint,  METH_VARARGS,  clearint_docstring },
	{ "minisatep_core",      py_minisatep_core,      METH_VARARGS,      core_docstring },
	{ "minisatep_model",     py_minisatep_model,     METH_VARARGS,     model_docstring },
	{ "minisatep_nof_vars",  py_minisatep_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "minisatep_nof_cls",   py_minisatep_nof_cls,   METH_VARARGS,      ncls_docstring },
	{ "minisatep_del",       py_minisatep_del,       METH_VARARGS,       del_docstring },
	{ "minisatep_acc_stats", py_minisatep_acc_stats, METH_VARARGS,  acc_stat_docstring },
	{ "minisatep_pconn",     py_minisatep_pconn,     METH_VARARGS,     pconn_docstring },
	{ "minisatep_pdisconn",  py_minisatep_pdisconn,  METH_VARARGS,  pdisconn_docstring },
	{ "minisatep_penable",   py_minisatep_penable,   METH_VARARGS,   penable_docstring },
	{ "minisatep_pdisable",  py_minisatep_pdisable,  METH_VARARGS,  pdisable_docstring },
	{ "minisatep_pactive",   py_minisatep_pactive,   METH_VARARGS,   pactive_docstring },
	{ "minisatep_vobserve",  py_minisatep_vobserve,  METH_VARARGS,  vobserve_docstring },
	{ "minisatep_vignore",   py_minisatep_vignore,   METH_VARARGS,   vignore_docstring },
	{ "minisatep_vreset",    py_minisatep_vreset,    METH_VARARGS,    vreset_docstring },
	{ "minisatep_isdeclit",  py_minisatep_isdeclit,  METH_VARARGS,  isdeclit_docstring },
#endif
#ifdef WITH_KISSAT404
	{ "kissat404_new",       py_kissat404_new,       METH_VARARGS,       new_docstring },
	{ "kissat404_add_cl",    py_kissat404_add_cl,    METH_VARARGS,     addcl_docstring },
	{ "kissat404_solve",     py_kissat404_solve,     METH_VARARGS,     solve_docstring },
	{ "kissat404_solve_lim", py_kissat404_solve_lim, METH_VARARGS,       lim_docstring },
	{ "kissat404_cbudget",   py_kissat404_cbudget,   METH_VARARGS,   cbudget_docstring },
	{ "kissat404_dbudget",   py_kissat404_dbudget,   METH_VARARGS,   dbudget_docstring },
	{ "kissat404_model",     py_kissat404_model,     METH_VARARGS,     model_docstring },
	{ "kissat404_nof_vars",  py_kissat404_nof_vars,  METH_VARARGS,     nvars_docstring },
	{ "kissat404_del",       py_kissat404_del,       METH_VARARGS,       del_docstring },
#endif
	{ NULL, NULL, 0, NULL }
};

extern "C" {

// signal handler for SIGINT
//=============================================================================
static void sigint_handler(int signum)
{
	longjmp(env, -1);
}

#if PY_MAJOR_VERSION >= 3
// PyInt_asLong()
//=============================================================================
static int pyint_to_cint(PyObject *i_obj)
{
	long v = PyLong_AsLong(i_obj);

	if (v == -1 && PyErr_Occurred())
		return 0;

	if (v > INT_MAX || v < -INT_MAX) {
		PyErr_SetString(PyExc_ValueError, "integer out of range");
		return 0;
	}

	return (int)v;
}

// PyInt_fromLong()
//=============================================================================
static PyObject *pyint_from_cint(int i)
{
	return PyLong_FromLong(i);
}

// PyInt_Check()
//=============================================================================
static int pyint_check(PyObject *i_obj)
{
	return PyLong_Check(i_obj);
}

// PyCapsule_New()
//=============================================================================
static PyObject *void_to_pyobj(void *ptr)
{
	return PyCapsule_New(ptr, NULL, NULL);
}

// PyCapsule_GetPointer()
//=============================================================================
static void *pyobj_to_void(PyObject *obj)
{
	return PyCapsule_GetPointer(obj, NULL);
}

// module initialization
//=============================================================================
static struct PyModuleDef module_def = {
	PyModuleDef_HEAD_INIT,
	"pysolvers",       /* m_name */
	module_docstring,  /* m_doc */
	-1,                /* m_size */
	module_methods,    /* m_methods */
	NULL,              /* m_reload */
	NULL,              /* m_traverse */
	NULL,              /* m_clear */
	NULL,              /* m_free */
};

PyMODINIT_FUNC PyInit_pysolvers(void)
{
	PyObject *m = PyModule_Create(&module_def);

	if (m == NULL)
		return NULL;

#ifdef Py_GIL_DISABLED
	// the module does not rely on the GIL, so it can run without it on
	// free-threaded builds of Python; note that a solver object must
	// still not be used by several threads at once, except for
	// interrupting it
	PyUnstable_Module_SetGIL(m, Py_MOD_GIL_NOT_USED);
#endif

	SATError = PyErr_NewException((char *)"pysolvers.error", NULL, NULL);
	Py_INCREF(SATError);

	if (PyModule_AddObject(m, "error", SATError) < 0) {
		Py_DECREF(SATError);
		return NULL;
	}

	return m;
}
#else
// PyInt_asLong()
//=============================================================================
static int pyint_to_cint(PyObject *i_obj)
{
	return PyInt_AsLong(i_obj);
}

// PyInt_fromLong()
//=============================================================================
static PyObject *pyint_from_cint(int i)
{
	return PyInt_FromLong(i);
}

// PyInt_Check()
//=============================================================================
static int pyint_check(PyObject *i_obj)
{
	return PyInt_Check(i_obj);
}

// PyCObject_FromVoidPtr()
//=============================================================================
static PyObject *void_to_pyobj(void *ptr)
{
	return PyCObject_FromVoidPtr(ptr, NULL);
}

// PyCObject_AsVoidPtr()
//=============================================================================
static void *pyobj_to_void(PyObject *obj)
{
	return PyCObject_AsVoidPtr(obj);
}

// module initialization
//=============================================================================
PyMODINIT_FUNC initpysolvers(void)
{
	PyObject *m = Py_InitModule3("pysolvers", module_methods,
			module_docstring);

	if (m == NULL)
		return;

	SATError = PyErr_NewException((char *)"pysolvers.error", NULL, NULL);
	Py_INCREF(SATError);
	PyModule_AddObject(m, "error", SATError);
}
#endif

// auxiliary function for translating an iterable to a vector<int>
//=============================================================================
static bool pyiter_to_vector(PyObject *obj, vector<int>& vect, int& max_var)
{
	PyObject *i_obj = PyObject_GetIter(obj);

	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		vect.push_back(l);

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

// auxiliary function for translating a dictionary var -> float to vectors
//=============================================================================
static bool pydict_to_acts(PyObject *obj, vector<int>& vars,
		vector<double>& acts, int& max_var)
{
	if (!PyDict_Check(obj)) {
		PyErr_SetString(SATError, "Activities must be given as a dictionary");
		return false;
	}

	PyObject  *key, *val;
	Py_ssize_t pos = 0;

	while (PyDict_Next(obj, &pos, &key, &val)) {
		long   v = PyLong_AsLong(key);
		double a = PyFloat_AsDouble(val);

		if (PyErr_Occurred())
			return false;

		if (v <= 0 || v > INT_MAX) {
			PyErr_SetString(SATError, "Activities are set for variables, not literals");
			return false;
		}

		// solvers rescale their own activities below this value;
		// a value above it would break the heap's ordering
		if (!(a <= 1e100)) {
			PyErr_SetString(SATError, "Activity is NaN or above 1e100");
			return false;
		}

		vars.push_back((int)v);
		acts.push_back(a);

		if (v > max_var)
			max_var = (int)v;
	}

	return true;
}

// auxiliary function for translating an iterable of variables to a vector<int>
//=============================================================================
static bool pyiter_to_vars(PyObject *obj, vector<int>& vars)
{
	int max_var = 0;

	if (!pyiter_to_vector(obj, vars, max_var))
		return false;

	for (int v : vars)
		if (v <= 0) {
			PyErr_SetString(SATError, "Expected variables, not literals");
			return false;
		}

	return true;
}

// auxiliary function for translating activities to a Python list
//=============================================================================
static PyObject *acts_to_pylist(const vector<double>& acts)
{
	PyObject *ret = PyList_New(acts.size());

	for (size_t i = 0; i < acts.size(); ++i)
		PyList_SetItem(ret, i, PyFloat_FromDouble(acts[i]));

	return ret;
}
// auxiliary function for translating an iterable to a vector<PyObject*>
//=============================================================================
static bool pyiter_to_pyitervector(PyObject *obj, vector<PyObject*>& vect)
{
	PyObject *i_obj = PyObject_GetIter(obj);

	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!PyList_Check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			// TODO also need to decref everything in vect
			PyErr_SetString(PyExc_TypeError, "list expected");
			return false;
		}
		vect.push_back(l_obj); // PyIter_Next() already returns a new reference
	}

	Py_DECREF(i_obj);
	return true;
}

// auxiliary function for converting a C++ vector to a Python list
// this might be inefficient as we construct a new list and
// populate it with the values of the vector
//=============================================================================
PyObject *vector_to_pylist(const std::vector<int> &vec) {
	PyObject *pylist = PyList_New(vec.size());
	if (pylist == NULL) {
		PyErr_SetString(PyExc_RuntimeError, "Could not create python list from vector.");
		return NULL;
	}

	Py_ssize_t index = 0;
	for (auto v = vec.cbegin(); v != vec.cend(); ++v) {
		PyObject *pyv = pyint_from_cint(*v);
		if (pyv == NULL) {
			Py_DECREF(pylist);
			PyErr_SetString(PyExc_RuntimeError, "Could not create python int from int in vector.");
			return NULL;
		}
		PyList_SET_ITEM(pylist, index, pyv);
		index++;
	}

	return pylist;
}

// flushing a proof stream
//=============================================================================
static PyObject *py_flushpr(PyObject *self, PyObject *args)
{
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "O", &p_obj))
		return NULL;

	// the solver writes the proof through a FILE* of its own layered over
	// the descriptor Python passed to it; whatever is still sitting in
	// that stream's buffer has not reached the descriptor yet, so reading
	// the file from Python without a flush can return a truncated proof
	if (p_obj != Py_None) {
		FILE *fp = (FILE *)pyobj_to_void(p_obj);

		if (fp == NULL)
			return NULL;

		fflush(fp);
	}

	Py_RETURN_NONE;
}

// API for CaDiCaL 1.0.3
//=============================================================================
#ifdef WITH_CADICAL103
static PyObject *py_cadical103_new(PyObject *self, PyObject *args)
{
	CaDiCaL103::Solver *s = new CaDiCaL103::Solver;

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

//
//=============================================================================
static PyObject *py_cadical103_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	// clause iterator
	PyObject *i_obj = PyObject_GetIter(c_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Clause does not seem to be an iterable object.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->add(l);
	}

	s->add(0);
	Py_DECREF(i_obj);

	PyObject *ret = PyBool_FromLong((long)true);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical103_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)PyCObject_AsVoidPtr(s_obj);

	FILE *cd_trace_fp = PyFile_AsFile(p_obj);

	s->trace_proof(cd_trace_fp, "<py_fobj>");
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	FILE *cd_trace_fp = fdopen(fd, "w+");
	if (cd_trace_fp == NULL) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(cd_trace_fp);
	s->trace_proof(cd_trace_fp, "<py_fobj>");
	Py_INCREF(p_obj);
#endif

	s->set("binary", 0);

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)cd_trace_fp);
}

//
//=============================================================================
static PyObject *py_cadical103_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(a_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->assume(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	bool res = s->solve() == 10 ? true : false;

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PyObject *ret = PyBool_FromLong((long)res);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical103_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(a_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->assume(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	int res = s->solve();
	res = (res == 10 ? 1 : (res == 20 ? -1 : 0));

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PyObject *ret = pyint_from_cint(res);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical103_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->limit("conflicts", (int)budget);
	else
		s->limit("conflicts", -1);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical103_dbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->limit("decisions", (int)budget);
	else
		s->limit("decisions", -1);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical103_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	int size = (int)PyList_Size(a_obj);

	vector<int> c;
	for (int i = 0; i < size; ++i) {
		PyObject *l_obj = PyList_GetItem(a_obj, i);
		int l = pyint_to_cint(l_obj);

		if (s->failed(l))
			c.push_back(l);
	}

	PyObject *core = PyList_New(c.size());
	for (size_t i = 0; i < c.size(); ++i) {
		PyObject *lit = pyint_from_cint(c[i]);
		PyList_SetItem(core, i, lit);
	}

	if (c.size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical103_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	int maxvar = s->vars();
	if (maxvar) {
		PyObject *model = PyList_New(maxvar);
		for (int i = 1; i <= maxvar; ++i) {
			int l = s->val(i) > 0 ? i : -i;

			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical103_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->vars();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical103_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->irredundant() + s->redundant();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical103_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (p_obj != Py_None)
		PyFile_DecUseCount((PyFileObject *)p_obj);
#else
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (p_obj != Py_None)
		Py_DECREF(p_obj);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical103_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	CaDiCaL103::Solver *s = (CaDiCaL103::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->restarts(),
		"conflicts", (Py_ssize_t)s->conflicts(),
		"decisions", (Py_ssize_t)s->decisions(),
		"propagations", (Py_ssize_t)s->propagations()
	);
}
#endif  // WITH_CADICAL103

// API for CaDiCaL 1.5.3
//=============================================================================
#ifdef WITH_CADICAL153
static PyObject *py_cadical153_new(PyObject *self, PyObject *args)
{
	CaDiCaL153::Solver *s = new CaDiCaL153::Solver;

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

//
//=============================================================================
static PyObject *py_cadical153_set(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	const char *name;
	int64_t value;

	if (!PyArg_ParseTuple(args, "Osl", &s_obj, &name, &value))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	// set the parameter
	CaDiCaL153::State temp = s->state();
	s->set_state(CaDiCaL153::State::CONFIGURING); // temporarily set state to configuring to enable option setting
	s->set(name, value);
	s->set_state(temp); // restore the original state

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical153_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	// clause iterator
	PyObject *i_obj = PyObject_GetIter(c_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Clause does not seem to be an iterable object.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->add(l);
	}

	s->add(0);
	Py_DECREF(i_obj);

	PyObject *ret = PyBool_FromLong((long)true);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical153_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)PyCObject_AsVoidPtr(s_obj);

	FILE *cd_trace_fp = PyFile_AsFile(p_obj);

	s->trace_proof(cd_trace_fp, "<py_fobj>");
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	FILE *cd_trace_fp = fdopen(fd, "w+");
	if (cd_trace_fp == NULL) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(cd_trace_fp);
	s->trace_proof(cd_trace_fp, "<py_fobj>");
	Py_INCREF(p_obj);
#endif

	s->set("binary", 0);

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)cd_trace_fp);
}

//
//=============================================================================
static PyObject *py_cadical153_process(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int rounds;
	int block;
	int cover;
	int condition;
	int decompose;
	int elim;
	int probe;
	int probehbr;
	int subsume;
	int ternary;
	int transred;
	int vivify;
	PyObject *f_obj;  // variables to freeze
	int main_thread;

        if (!PyArg_ParseTuple(args, "OiiiiiiiiiiiiOi", &s_obj, &rounds, &block,
                              &cover, &condition, &decompose, &elim, &probe,
                              &probehbr, &subsume, &ternary, &transred,
                              &vivify, &f_obj, &main_thread))
          return NULL;

        // get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	// set the options
	CaDiCaL153::State temp = s->state();
	s->set_state(CaDiCaL153::State::CONFIGURING); // temporarily set state to configuring to enable option setting
	s->set("block",     block    );
	s->set("cover",     cover    );
	s->set("condition", condition);
	s->set("decompose", decompose);
	s->set("elim",      elim     );
	s->set("probe",     probe    );
	s->set("probehbr",  probehbr );
	s->set("subsume",   subsume  );
	s->set("ternary",   ternary  );
	s->set("transred",  transred );
	s->set("vivify",    vivify   );
	s->set_state(temp);

	// iterator over the litarals to freeze
	PyObject *i_obj = PyObject_GetIter(f_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->freeze(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	vector<vector<int>> dest;
	int st = s->simplify(rounds);
	s->get_dimacs(dest);

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	// creating the resulting clause set
	PyObject *dest_obj = PyList_New(dest.size());
	for (size_t i = 0; i < dest.size(); ++i) {
		PyObject *cl_obj = PyList_New(dest[i].size());

		for (size_t j = 0; j < dest[i].size(); ++j) {
			PyObject *lit_obj = pyint_from_cint(dest[i][j]);
			PyList_SetItem(cl_obj, j, lit_obj);
		}

		PyList_SetItem(dest_obj, i, cl_obj);
	}

	PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)st, dest_obj);
	Py_DECREF(dest_obj);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical153_restore(PyObject *self, PyObject *args)
{
	PyObject *s_obj;  // solver
	PyObject *m_obj;  // model for the processed formula

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &m_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	// model for the processed formula
	vector<int> pmod; int dummy_max = 0;
	if (pyiter_to_vector(m_obj, pmod, dummy_max) == false)
		return NULL;

	// model for the original formula
	std::vector<bool> omod = s->extend(pmod);

	// translating it to Python List
	PyObject *ret = PyList_New(s->vars());
	for (size_t i = 1; i < omod.size(); i++)
		PyList_SetItem(ret, i - 1, pyint_from_cint(omod[i] ? +i : -i));

	return ret;
}

//
//=============================================================================
static PyObject *py_cadical153_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(a_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->assume(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	bool res = s->solve() == 10 ? true : false;

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PyObject *ret = PyBool_FromLong((long)res);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical153_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(a_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->assume(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	int res = s->solve();
	res = (res == 10 ? 1 : (res == 20 ? -1 : 0));

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PyObject *ret = pyint_from_cint(res);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical153_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);
	std::vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	if (s->vars() < max_var)
		s->reserve(max_var);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	std::vector<int> p;
	bool res = s->prop_check(a, p, save_phases);

	PyObject *propagated = PyList_New(p.size());
	for (int i = 0; i < p.size(); ++i) {
		int l = p[i];
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(propagated, i, lit);
	}

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
	Py_DECREF(propagated);

	return ret;
}

//
//=============================================================================
static PyObject *py_cadical153_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(p_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->phase(l);
	}

	Py_DECREF(i_obj);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical153_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->limit("conflicts", (int)budget);
	else
		s->limit("conflicts", -1);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical153_dbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->limit("decisions", (int)budget);
	else
		s->limit("decisions", -1);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical153_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	int size = (int)PyList_Size(a_obj);

	vector<int> c;
	for (int i = 0; i < size; ++i) {
		PyObject *l_obj = PyList_GetItem(a_obj, i);
		int l = pyint_to_cint(l_obj);

		if (s->failed(l))
			c.push_back(l);
	}

	PyObject *core = PyList_New(c.size());
	for (size_t i = 0; i < c.size(); ++i) {
		PyObject *lit = pyint_from_cint(c[i]);
		PyList_SetItem(core, i, lit);
	}

	if (c.size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical153_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	int maxvar = s->vars();
	if (maxvar) {
		PyObject *model = PyList_New(maxvar);
		for (int i = 1; i <= maxvar; ++i) {
			int l = s->val(i) > 0 ? i : -i;

			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical153_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->vars();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical153_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->irredundant() + s->redundant();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical153_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (p_obj != Py_None)
		PyFile_DecUseCount((PyFileObject *)p_obj);
#else
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (p_obj != Py_None)
		Py_DECREF(p_obj);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical153_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	CaDiCaL153::Solver *s = (CaDiCaL153::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->restarts(),
		"conflicts", (Py_ssize_t)s->conflicts(),
		"decisions", (Py_ssize_t)s->decisions(),
		"propagations", (Py_ssize_t)s->propagations()
	);
}
#endif  // WITH_CADICAL153

// API for CaDiCaL 1.9.5
//=============================================================================
#ifdef WITH_CADICAL195
static PyObject *py_cadical195_new(PyObject *self, PyObject *args)
{
	CaDiCaL195::Solver *s = new CaDiCaL195::Solver;

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

//
//=============================================================================
static PyObject *py_cadical195_set(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	const char *name;
	int64_t value;

	if (!PyArg_ParseTuple(args, "Osl", &s_obj, &name, &value))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	// set the parameter
	CaDiCaL195::State temp = s->state();
	s->set_state(CaDiCaL195::State::CONFIGURING); // temporarily set state to configuring to enable option setting
	s->set(name, value);
	s->set_state(temp); // restore the original state

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	// clause iterator
	PyObject *i_obj = PyObject_GetIter(c_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Clause does not seem to be an iterable object.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->add(l);
	}

	s->add(0);
	Py_DECREF(i_obj);

	PyObject *ret = PyBool_FromLong((long)true);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical195_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)PyCObject_AsVoidPtr(s_obj);

	FILE *cd_trace_fp = PyFile_AsFile(p_obj);

	s->trace_proof(cd_trace_fp, "<py_fobj>");
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	FILE *cd_trace_fp = fdopen(fd, "w+");
	if (cd_trace_fp == NULL) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(cd_trace_fp);
	s->trace_proof(cd_trace_fp, "<py_fobj>");
	Py_INCREF(p_obj);
#endif

	s->set("binary", 0);

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)cd_trace_fp);
}

//
//=============================================================================
static PyObject *py_cadical195_process(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int rounds;
	int block;
	int cover;
	int condition;
	int decompose;
	int elim;
	int probe;
	int probehbr;
	int subsume;
	int ternary;
	int transred;
	int vivify;
	PyObject *f_obj;  // variables to freeze
	int main_thread;

        if (!PyArg_ParseTuple(args, "OiiiiiiiiiiiiOi", &s_obj, &rounds, &block,
                              &cover, &condition, &decompose, &elim, &probe,
                              &probehbr, &subsume, &ternary, &transred,
                              &vivify, &f_obj, &main_thread))
          return NULL;

        // get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	// set the options
	CaDiCaL195::State temp = s->state();
	s->set_state(CaDiCaL195::State::CONFIGURING); // temporarily set state to configuring to enable option setting
	s->set("block",     block    );
	s->set("cover",     cover    );
	s->set("condition", condition);
	s->set("decompose", decompose);
	s->set("elim",      elim     );
	s->set("probe",     probe    );
	s->set("probehbr",  probehbr );
	s->set("subsume",   subsume  );
	s->set("ternary",   ternary  );
	s->set("transred",  transred );
	s->set("vivify",    vivify   );
	s->set_state(temp);

	// iterator over the litarals to freeze
	PyObject *i_obj = PyObject_GetIter(f_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->freeze(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	vector<vector<int>> dest;
	int st = s->simplify(rounds);
	s->get_dimacs(dest);

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	// creating the resulting clause set
	PyObject *dest_obj = PyList_New(dest.size());
	for (size_t i = 0; i < dest.size(); ++i) {
		PyObject *cl_obj = PyList_New(dest[i].size());

		for (size_t j = 0; j < dest[i].size(); ++j) {
			PyObject *lit_obj = pyint_from_cint(dest[i][j]);
			PyList_SetItem(cl_obj, j, lit_obj);
		}

		PyList_SetItem(dest_obj, i, cl_obj);
	}

	PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)st, dest_obj);
	Py_DECREF(dest_obj);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical195_restore(PyObject *self, PyObject *args)
{
	PyObject *s_obj;  // solver
	PyObject *m_obj;  // model for the processed formula

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &m_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	// model for the processed formula
	vector<int> pmod; int dummy_max = 0;
	if (pyiter_to_vector(m_obj, pmod, dummy_max) == false)
		return NULL;

	// model for the original formula
	std::vector<bool> omod = s->extend(pmod);

	// translating it to Python List
	PyObject *ret = PyList_New(s->vars());
	for (size_t i = 1; i < omod.size(); i++)
		PyList_SetItem(ret, i - 1, pyint_from_cint(omod[i] ? +i : -i));

	return ret;
}

//
//=============================================================================
static thread_local bool pycadical195_callback_failed = false;

//
//=============================================================================
static PyObject *py_cadical195_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	pycadical195_callback_failed = false;

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(a_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->assume(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	bool res = s->solve() == 10 ? true : false;

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	if (pycadical195_callback_failed || PyErr_Occurred())
		return NULL;

	PyObject *ret = PyBool_FromLong((long)res);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical195_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	pycadical195_callback_failed = false;

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(a_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->assume(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	int res = s->solve();
	res = (res == 10 ? 1 : (res == 20 ? -1 : 0));

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	if (pycadical195_callback_failed || PyErr_Occurred())
		return NULL;

	PyObject *ret = pyint_from_cint(res);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical195_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	pycadical195_callback_failed = false;
	std::vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	if (s->vars() < max_var)
		s->reserve(max_var);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	std::vector<int> p;
	bool res = s->prop_check(a, p, save_phases);

	PyObject *propagated = PyList_New(p.size());
	for (int i = 0; i < p.size(); ++i) {
		int l = p[i];
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(propagated, i, lit);
	}

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	if (pycadical195_callback_failed || PyErr_Occurred())
		return NULL;

	PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
	Py_DECREF(propagated);

	return ret;
}

//
//=============================================================================
static PyObject *py_cadical195_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(p_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->phase(l);
	}

	Py_DECREF(i_obj);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->limit("conflicts", (int)budget);
	else
		s->limit("conflicts", -1);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_dbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->limit("decisions", (int)budget);
	else
		s->limit("decisions", -1);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	int size = (int)PyList_Size(a_obj);

	vector<int> c;
	for (int i = 0; i < size; ++i) {
		PyObject *l_obj = PyList_GetItem(a_obj, i);
		int l = pyint_to_cint(l_obj);

		if (s->failed(l))
			c.push_back(l);
	}

	PyObject *core = PyList_New(c.size());
	for (size_t i = 0; i < c.size(); ++i) {
		PyObject *lit = pyint_from_cint(c[i]);
		PyList_SetItem(core, i, lit);
	}

	if (c.size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	int maxvar = s->vars();
	if (maxvar) {
		PyObject *model = PyList_New(maxvar);
		for (int i = 1; i <= maxvar; ++i) {
			int l = s->val(i) > 0 ? i : -i;

			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->vars();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical195_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->irredundant() + s->redundant();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical195_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (p_obj != Py_None)
		PyFile_DecUseCount((PyFileObject *)p_obj);
#else
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (p_obj != Py_None)
		Py_DECREF(p_obj);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->restarts(),
		"conflicts", (Py_ssize_t)s->conflicts(),
		"decisions", (Py_ssize_t)s->decisions(),
		"propagations", (Py_ssize_t)s->propagations()
	);
}

//
//=============================================================================
class PyExternalPropagator : public CaDiCaL195::ExternalPropagator {
private:
	PyObject *py_prop;
	// cached methods of the propagator (NULL if missing)
	PyObject *m_assign, *m_level, *m_backtrack, *m_check, *m_decide;
	PyObject *m_propagate, *m_reason, *m_add, *m_has;
	std::vector<int> provide_reason_queue;
	std::vector<int> add_clause_queue;
	std::vector<int> propagations_queue;
	std::vector<PyObject*> reason_clauses; // if propagate_gives_reason = true
	std::vector<PyObject*> ext_clauses; // if multi_clause = true
	// propagate() is called repeatedly until it reaches its fixpoint:
	// did its last call return literals, and has the propagator been
	// notified of anything since then?
	bool pyprop_batch;
	bool pyprop_events;
public:
	bool passive;
	bool enable;
	bool disable;
	int zero_level;
	bool combined_has_clause;
	bool multi_clause;
	bool propagate_gives_reason;
	PyExternalPropagator (PyObject *py_propagator) {
		if (PyErr_Occurred()) {
			PyErr_Print();
		}
		py_prop = py_propagator;
		passive = enable = disable = false;
		zero_level = true;
		combined_has_clause = true;
		multi_clause = false;
		propagate_gives_reason = false;
		pyprop_batch = pyprop_events = false;
		pycadical195_callback_failed = false;
		pyprop_cache();
	}

	// get a method of the python propagator; NULL if it is missing
	PyObject *pyprop_method(const char *name) {
		PyObject *meth = PyObject_GetAttrString(py_prop, name);
		if (meth == NULL)
			PyErr_Clear();
		return meth;
	}
	// cache all the methods, so that they are not looked up by name in
	// every single callback (which is expensive)
	void pyprop_cache() {
		m_assign    = pyprop_method("on_assignment");
		m_level     = pyprop_method("on_new_level");
		m_backtrack = pyprop_method("on_backtrack");
		m_check     = pyprop_method("check_model");
		m_decide    = pyprop_method("decide");
		m_propagate = pyprop_method("propagate");
		m_reason    = pyprop_method("provide_reason");
		m_add       = pyprop_method("add_clause");
		m_has       = pyprop_method("has_clause");
	}
	// release the cached methods
	void pyprop_uncache() {
		Py_CLEAR(m_assign); Py_CLEAR(m_level); Py_CLEAR(m_backtrack);
		Py_CLEAR(m_check); Py_CLEAR(m_decide); Py_CLEAR(m_propagate);
		Py_CLEAR(m_reason); Py_CLEAR(m_add); Py_CLEAR(m_has);
	}
	// call a cached method with up to two arguments; if the method is
	// missing, it is called by name, which reports the error as before
	PyObject *pyprop_call(PyObject *meth, const char *name,
			PyObject *arg1 = NULL, PyObject *arg2 = NULL) {
		if (meth != NULL)
			return PyObject_CallFunctionObjArgs(meth, arg1, arg2, NULL);

		PyObject *pyname = PyUnicode_FromString(name);
		if (pyname == NULL)
			return NULL;
		PyObject *res = PyObject_CallMethodObjArgs(py_prop, pyname, arg1, arg2, NULL);
		Py_DECREF(pyname);
		return res;
	}
	// call a cached method with integer arguments
	PyObject *pyprop_call_int(PyObject *meth, const char *name, int a1) {
		PyObject *arg1 = PyLong_FromLong(a1);
		if (arg1 == NULL)
			return NULL;
		PyObject *res = pyprop_call(meth, name, arg1);
		Py_DECREF(arg1);
		return res;
	}
	PyObject *pyprop_call_int(PyObject *meth, const char *name, int a1, int a2) {
		PyObject *arg1 = PyLong_FromLong(a1), *arg2 = PyLong_FromLong(a2);
		if (arg1 == NULL || arg2 == NULL) {
			Py_XDECREF(arg1); Py_XDECREF(arg2);
			return NULL;
		}
		PyObject *res = pyprop_call(meth, name, arg1, arg2);
		Py_DECREF(arg1); Py_DECREF(arg2);
		return res;
	}

	// dereference the python propagator
	bool pyprop_delete() {
		if (py_prop == NULL) {
			return false;
		}
		pyprop_uncache();
		Py_DECREF(py_prop);
		py_prop = NULL;
		return true;
	}
	// check if a python propagator is attached
	bool pyprop_has() {
		if (py_prop == NULL) {
			return false;
		}
		return true;
	}
	// attach a python propagator (for use if we later want to implement something that
	// allows us to detach and reattach propagators on the fly)
	bool pyprop_reattach(PyObject *py_propagator) {
		if (py_prop == NULL) {
			pyprop_delete();
		}
		pyprop_uncache();
		py_prop = py_propagator;
		pyprop_cache();
		return true; // TODO add error checking
	}
	// Notify the propagator about assignments to observed variables.
	// The notification is not necessarily eager. It usually happens before
	// the call of propagator callbacks and when a driving clause is leading
	// to an assignment.
	//
	void notify_assignment (int lit, bool is_fixed) {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return;
		}

		if (!zero_level && passive && !is_fixed)
			return;

		pyprop_events = true;
		PyObject *status = pyprop_call_int(m_assign, "on_assignment", lit, is_fixed);
		if (status == NULL) {
			pycadical195_callback_failed = true;
			return;
		}
		Py_DECREF(status);
	}
	void notify_new_decision_level () {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return;
		}

		if (enable && zero_level) {
			/* enabling at level 0 only! */
			passive = false;
			enable  = false;
		}

		zero_level = false;

		if (passive)
			return;

		pyprop_events = true;
		PyObject *status = pyprop_call(m_level, "on_new_level");
		if (status == NULL) {
			pycadical195_callback_failed = true;
			return;
		}
		Py_DECREF(status);
	}
	void notify_backtrack (size_t new_level) {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return;
		}

		if (!passive) {
			propagations_queue.clear(); // we need to clear propagation
						    // queue when backtracking!

			pyprop_events = true;
			PyObject *status = pyprop_call_int(m_backtrack, "on_backtrack", (int)new_level);
			if (status == NULL) {
				pycadical195_callback_failed = true;
				return;
			}
			Py_DECREF(status);
		}

		zero_level = (new_level == 0);

		if (disable && zero_level) {
			/* disable at level 0 only! */
			passive = true;
			disable = false;
		}
	}

	// Check by the external propagator the found complete solution (after
	// solution reconstruction). If it returns false, the propagator must
	// provide an external clause during the next callback.
	//
	bool cb_check_found_model (const std::vector<int> &model) {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return true;
		}

		// convert to python list
		PyObject *pylist = vector_to_pylist(model);

		if (pylist == NULL) {
			PyErr_SetString(PyExc_RuntimeError, "Could not convert from vector to python list.");
			return false;
		}
		PyObject *status = pyprop_call(m_check, "check_model", pylist);
		if (status == NULL) {
			Py_DECREF(pylist);
			pycadical195_callback_failed = true;
			return true;
		}
		int res = PyObject_IsTrue(status);
		if (res == -1) {
			Py_DECREF(pylist);
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Error converting check_model return to C boolean");
			return false;
		}
		Py_DECREF(pylist);
		Py_DECREF(status);
		return res;
	}

	// Ask the external propagator for the next decision literal. If it
	// returns 0, the solver makes its own choice.
	//
	int cb_decide () {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return 0;
		}

		if (passive)
			return 0;

		PyObject *status = pyprop_call(m_decide, "decide");
		if (status == NULL) {
			pycadical195_callback_failed = true;
			return 0;
		}
		int result = pyint_to_cint(status);

		if (PyErr_Occurred() != NULL) {
			Py_DECREF(status);
			pycadical195_callback_failed = true;
			return 0;
		}
		Py_DECREF(status);
		return result;
	}

	// Ask the external propagator if there is an external propagation to make
	// under the current assignment. It returns either a literal to be
	// propagated or 0, indicating that there is no external propagation under
	// the current assignment.
	//
	int cb_propagate () {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return 0;
		}

		if (!zero_level && passive)
			return 0;

		int res = 0;
		// if propagate gives reason, we use reason_clauses queue
		if (propagate_gives_reason) {
			// if queue is empty
			if (reason_clauses.empty()) {
				// call python method
				PyObject *status = pyprop_call(m_propagate, "propagate");
				if (status == NULL) {
					pycadical195_callback_failed = true;
					return 0;
				}

				// put into queue
				//check if the list is empty
				if (PyList_Check(status)) {
					if (PyList_GET_SIZE(status) > 0) {
						bool succ = pyiter_to_pyitervector(status, reason_clauses);
						if (!succ) {
							PyErr_SetString(PyExc_RuntimeError, "Could not convert return value of 'propagate' to vector.");
							Py_DECREF(status);
							pycadical195_callback_failed = true;
							return 0;
						}
						reverse(reason_clauses.begin(), reason_clauses.end());
					}
				} else {
					Py_DECREF(status);
					PyErr_SetString(PyExc_TypeError, "Python method 'provide reason' did not give a list return value.");
					pycadical195_callback_failed = true;
					return 0;
				}
				Py_DECREF(status);
			}
			if (!reason_clauses.empty()) {
				// get item from queue
				PyObject *sel = *reason_clauses.rbegin();
				// pop item
				reason_clauses.pop_back();
				// get first literal and put all values into add_reason_queue
				provide_reason_queue.clear();
				if (!PyList_Check(sel)) {
					PyErr_SetString(PyExc_TypeError, "'propagate' gave something that isn't a pylist.");
					Py_DECREF(sel);
					pycadical195_callback_failed = true;
					return 0;
				}
				int plist_size = PyList_GET_SIZE(sel);
				if (plist_size < 1) {
					PyErr_SetString(PyExc_ValueError, "Propagate gave an empty reason clause.");
					Py_DECREF(sel);
					pycadical195_callback_failed = true;
					return 0;
				}
				PyObject *plit = PyList_GET_ITEM(sel, 0); // get first item
				if (!pyint_check(plit)) {
					PyErr_SetString(PyExc_ValueError, "Propagate has a non-integer in its clauses.");
					Py_DECREF(sel);
					pycadical195_callback_failed = true;
					return 0;
				}
				res = pyint_to_cint(plit);
				provide_reason_queue.reserve(plist_size);
				for (int i = plist_size-1; i > 0; i--) {
					plit = PyList_GET_ITEM(sel, i); // get item
					if (!pyint_check(plit)) {
						PyErr_SetString(PyExc_ValueError, "Propagate has a non-integer in its clauses.");
						Py_DECREF(sel);
						pycadical195_callback_failed = true;
						return 0;
					}
					provide_reason_queue.push_back(pyint_to_cint(plit)); // push
				}
				provide_reason_queue.push_back(res);
			}

			return res;
		}
		// if queue is empty
		if (propagations_queue.empty()) {
			// the previous batch is used up: the propagator is called
			// again, so that it reaches its fixpoint before the solver
			// makes a decision; this is done only if it has been notified
			// of something since then, as otherwise it has nothing new to
			// say (this also prevents infinite loops on a propagator that
			// returns already satisfied literals over and over)
			if (pyprop_batch && !pyprop_events) {
				pyprop_batch = false;
				return 0;
			}

			// call python method
			pyprop_events = false;
			PyObject *status = pyprop_call(m_propagate, "propagate");
			if (status == NULL) {
				pycadical195_callback_failed = true;
				return 0;
			}
			if (propagate_gives_reason) { // get propagate to give: [[reason_clauses]] where first literal in clause is propagated

			}
			// put into queue
			int dummy_max = 0;
			//check if the list is empty
			if (PyList_Check(status)) {
				if (PyList_GET_SIZE(status) > 0) {
					pyiter_to_vector(status, propagations_queue, dummy_max);
					reverse(propagations_queue.begin(), propagations_queue.end());
				}
			} else {
				Py_DECREF(status);
				PyErr_SetString(PyExc_TypeError, "Python method 'propagate' did not give a list return value.");
				pycadical195_callback_failed = true;
				return 0;
			}
			Py_DECREF(status);

			pyprop_batch = !propagations_queue.empty();
		}
		if (!propagations_queue.empty()) {
			// get item from queue
			res = *propagations_queue.rbegin();
			// pop item
			propagations_queue.pop_back();
		}

		return res;
	}

	// Ask the external propagator for the reason clause of a previous
	// external propagation step (done by cb_propagate). The clause must be
	// added literal-by-literal closed with a 0. Further, the clause must
	// contain the propagated literal.
	//
	int cb_add_reason_clause_lit (int propagated_lit) {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return 0;
		}

		if (!zero_level && passive)
			return 0;

		int res = 0;
		// if queue is empty
		if (provide_reason_queue.empty()) {
			if (propagate_gives_reason) {
				// error?
				PyErr_SetString(PyExc_RuntimeError, "provide reason queue is empty, but it shouldn't be?");
				pycadical195_callback_failed = true;
				return 0;
			}
			// call python method
			PyObject *status = pyprop_call_int(m_reason, "provide_reason", propagated_lit);
			if (status == NULL) {
				pycadical195_callback_failed = true;
				return 0;
			}
			// put into queue
			int dummy_max = 0;
			//check if the list is empty
			if (PyList_Check(status)) {
				if (PyList_GET_SIZE(status) > 0) {
					pyiter_to_vector(status, provide_reason_queue, dummy_max);
				}
			} else {
				Py_DECREF(status);
				PyErr_SetString(PyExc_TypeError, "Python method 'provide reason' did not give a list return value.");
				pycadical195_callback_failed = true;
				return 0;
			}
			Py_DECREF(status);
		}
		if (!provide_reason_queue.empty()) {
			// get item from queue
			res = *provide_reason_queue.rbegin();
			// pop item
			provide_reason_queue.pop_back();
			// ensure we end with a 0
			if (provide_reason_queue.empty() && res != 0) {
				provide_reason_queue.push_back(0);
			}
		}

		return res;
	}

	// The following two functions are used to add external clauses to the
	// solver during the CDCL loop. The external clause is added
	// literal-by-literal and learned by the solver as an irredundant
	// (original) input clause. The clause can be arbitrary, but if it is
	// root-satisfied or tautology, the solver will ignore it without learning
	// it. Root-falsified literals are eagerly removed from the clause.
	// Falsified clauses trigger conflict analysis, propagating clauses
	// trigger propagation. In case chrono is 0, the solver backtracks to
	// propagate the new literal on the right decision level, otherwise it
	// potentially will be an out-of-order assignment on the current level.
	// Unit clauses always (unless root-satisfied, see above) trigger
	// backtracking (independently from the value of the chrono option and
	// independently from being falsified or satisfied or unassigned) to level
	// 0. Empty clause (or root falsified clause, see above) makes the problem
	// unsat and stops the search immediately. A literal 0 must close the
	// clause.
	//
	// The external propagator indicates that there is a clause to add.
	//
	// TODO check if this works and polish it up
	bool py_callmethod_to_vec (const char *name,std::vector<int>& outvect_int, std::vector<PyObject*>& outvect_pyobj) {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return false;
		}

		PyObject *status = pyprop_call(m_add, "add_clause");
		if (status == NULL) {
			pycadical195_callback_failed = true;
			return false;
		}
		// put into queue
		int dummy_max = 0;
		bool succ;
		if (!multi_clause) { //fill in add_clause_queue
			succ = pyiter_to_vector(status, outvect_int, dummy_max); // is a list of literals
		} else { // fill in ext_clauses
			succ = pyiter_to_pyitervector(status, outvect_pyobj); // is a list of clauses
		}
		if (!succ) {
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
			pycadical195_callback_failed = true;
			return false;
		}
		Py_DECREF(status);
		if (multi_clause) {
			if (outvect_pyobj.empty()) {
				return true;
			}
			// put a clause from outvect_pyobj into outvect_int if not empty
			PyObject *sel = *outvect_pyobj.rbegin();
			outvect_pyobj.pop_back();
			if (!pyiter_to_vector(sel, outvect_int, dummy_max)) {
				Py_DECREF(sel);
				PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
				pycadical195_callback_failed = true;
				return false;
			}
			Py_DECREF(sel);
		}
		return true;
	}
	bool cb_has_external_clause () {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return false;
		}

		if (combined_has_clause) {
			if (!(add_clause_queue.empty())) {
				perror("Warning: calling has_external clause while clauses are still in queue");
				add_clause_queue.clear();
			}
			if ((!(ext_clauses.empty())) && multi_clause) { // add_clause_queue should be empty
									// put item from ext_clauses into add_clause_queue
				int dummy_max = 0;
				// put a clause from outvect_pyobj into outvect_int
				PyObject *sel = *ext_clauses.rbegin();
				ext_clauses.pop_back();
				if (!pyiter_to_vector(sel, add_clause_queue, dummy_max)) {
					Py_DECREF(sel);
					PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
					return false;
				}
				Py_DECREF(sel);
				// return
				return !(add_clause_queue.empty());
			}
			// query has_clause
			if (!py_callmethod_to_vec("add_clause",add_clause_queue,ext_clauses)) {
				return false;
			}
			// if no clause, return false
			// if has clause, return true
			return !(add_clause_queue.empty());
		}
		PyObject *status = pyprop_call(m_has, "has_clause");
		if (status == NULL) {
			pycadical195_callback_failed = true;
			return false;
		}
		int res = PyObject_IsTrue(status);
		if (res == -1) {
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Error converting has_clause return to C boolean");
			pycadical195_callback_failed = true;
			return false;
		}
		Py_DECREF(status);
		return res;
	}

	// The actual function called to add the external clause.
	//
	int cb_add_external_clause_lit () {
		if (PyErr_Occurred()) {
			pycadical195_callback_failed = true;
			return 0;
		}

		if (combined_has_clause) {
			int val;
			// if queue empty, return 0
			if (add_clause_queue.empty()) {
				return 0;
			}
			// else pop from queue
			val = *add_clause_queue.rbegin();
			add_clause_queue.pop_back();
			return val;
		}
		int res = 0;
		// if queue is empty
		if ((!(ext_clauses.empty())) && multi_clause && (add_clause_queue.empty())) { // first check if we have a clause queued up
											      // put item from ext_clauses into add_clause_queue
			int dummy_max = 0;
			// put a clause from outvect_pyobj into outvect_int
			PyObject *sel = *ext_clauses.rbegin();
			ext_clauses.pop_back();
			if (!pyiter_to_vector(sel, add_clause_queue, dummy_max)) {
				Py_DECREF(sel);
				PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
				pycadical195_callback_failed = true;
				return 0;
			}
			Py_DECREF(sel);
		} else if (add_clause_queue.empty()) { // otherwise, call add_clause
			if (!py_callmethod_to_vec("add_clause",add_clause_queue,ext_clauses)) { // this should already load a clause into add_clause_queue
				return 0;
			}
		}

		if (!add_clause_queue.empty()) {
			// get item from queue
			res = *add_clause_queue.rbegin();
			// pop item
			add_clause_queue.pop_back();
			// some safety if user forgets to terminate with 0
			if (add_clause_queue.empty() && res != 0) {
				add_clause_queue.push_back(0);
			}
		}

		return res;
	}
};

static PyObject *py_cadical195_pconn(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *py_prop; // should be an already initialised version of the propagator
	if (!PyArg_ParseTuple(args, "OO", &s_obj, &py_prop))
		return NULL;

	Py_INCREF(py_prop);
	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	// create C class for the external propagator
	PyExternalPropagator *cprop = new PyExternalPropagator(py_prop);

	// if the propagator exposes callable has_clause(), use it to
	// distinguish between "no clause" and an actual empty external clause
	PyObject *has_clause = PyObject_GetAttrString(py_prop, "has_clause");
	if (has_clause != NULL) {
		if (PyCallable_Check(has_clause))
			cprop->combined_has_clause = false;
		Py_DECREF(has_clause);
	}
	else {
		PyErr_Clear();
	}

	// attach propagator
	s->connect_external_propagator(cprop);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_pdisconn(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	// TODO get the external propagator and Py_DECREF it (will need to extend solver.cpp with patch) - done but need to test
	PyExternalPropagator *cprop = (PyExternalPropagator*)(s->get_external_propagator());
	s->disconnect_external_propagator();
	cprop->pyprop_delete();
	delete cprop;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_penable(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	// get external propagator
	PyExternalPropagator *cprop = (PyExternalPropagator*)(s->get_external_propagator());

	if (cprop->zero_level || !cprop->passive) {
		// we are at level 0 => enable it now
		// alternatively, it is already active so
		// we need to turn off the flag "enable"
		cprop->passive = false;
		cprop->enable  = false;
	}
	else  // otherwise, mark as to enable in the future if currently passive
		cprop->enable = true;

	// if there was previously a flag to disable, drop it
	cprop->disable = false;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_pdisable(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	// get external propagator
	PyExternalPropagator *cprop = (PyExternalPropagator*)(s->get_external_propagator());

	if (cprop->zero_level || cprop->passive) {
		// we are at level 0 => disable it now
		// alternatively, it is already passive and
		// we need to turn off the flag "disable"
		cprop->passive = true;
		cprop->disable = false;
	}
	else  // otherwise, mark as to disable in the future if currently active
		cprop->disable = true;

	// if there was previously a flag to enable, drop it
	cprop->enable = false;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_pactive(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	// get external propagator
	PyExternalPropagator *cprop = (PyExternalPropagator*)(s->get_external_propagator());

	if (cprop->passive)
		Py_RETURN_FALSE;
	else
		Py_RETURN_TRUE;
}

//
//=============================================================================
static PyObject *py_cadical195_vobserve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int var;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &var))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	pycadical195_callback_failed = false;

	s->add_observed_var(var);

	if (pycadical195_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_vignore(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int var;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &var))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	pycadical195_callback_failed = false;

	s->remove_observed_var(var);

	if (pycadical195_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_vreset(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);
	pycadical195_callback_failed = false;

	s->reset_observed_vars();

	if (pycadical195_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical195_isdeclit(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int lit;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &lit))
		return NULL;

	// get pointer to solver
	CaDiCaL195::Solver *s = (CaDiCaL195::Solver *)pyobj_to_void(s_obj);

	if (s->is_decision(lit))
		Py_RETURN_TRUE;
	else
		Py_RETURN_FALSE;
}
#endif  // WITH_CADICAL195

#ifdef WITH_CADICAL300
static PyObject *py_cadical300_new(PyObject *self, PyObject *args)
{
	CaDiCaL300::Solver *s = new CaDiCaL300::Solver;

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

//
//=============================================================================
static PyObject *py_cadical300_set(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	const char *name;
	int64_t value;

	if (!PyArg_ParseTuple(args, "Osl", &s_obj, &name, &value))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	// set the parameter
	CaDiCaL300::State temp = s->state();
	s->set_state(CaDiCaL300::State::CONFIGURING); // temporarily set state to configuring to enable option setting
	s->set(name, value);
	s->set_state(temp); // restore the original state

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	std::vector<int> c;
	int max_var = -1;

	if (pyiter_to_vector(c_obj, c, max_var) == false)
		return NULL;

	if (s->vars() < max_var)
		s->resize(max_var);

	for (size_t i = 0; i < c.size(); ++i)
		s->add(c[i]);

	s->add(0);

	PyObject *ret = PyBool_FromLong((long)true);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical300_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)PyCObject_AsVoidPtr(s_obj);

	FILE *cd_trace_fp = PyFile_AsFile(p_obj);

	s->trace_proof(cd_trace_fp, "<py_fobj>");
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	FILE *cd_trace_fp = fdopen(fd, "w+");
	if (cd_trace_fp == NULL) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(cd_trace_fp);
	s->trace_proof(cd_trace_fp, "<py_fobj>");
	Py_INCREF(p_obj);
#endif

	s->set("binary", 0);

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)cd_trace_fp);
}

//
//=============================================================================
static PyObject *py_cadical300_process(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int rounds;
	int backbone;
	int block;
	int cover;
	int condition;
	int congruence;
	int decompose;
	int elim;
	int probe;
	int probehbr;
	int subsume;
	int sweep;
	int ternary;
	int transred;
	int vivify;
	PyObject *f_obj;  // variables to freeze
	int main_thread;

        if (!PyArg_ParseTuple(args, "OiiiiiiiiiiiiiiiOi", &s_obj, &rounds,
                              &backbone, &block, &cover, &condition,
                              &congruence, &decompose, &elim, &probe,
                              &probehbr, &subsume, &sweep, &ternary,
                              &transred, &vivify, &f_obj, &main_thread))
          return NULL;

        // get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	// set the options
	CaDiCaL300::State temp = s->state();
	s->set_state(CaDiCaL300::State::CONFIGURING); // temporarily set state to configuring to enable option setting
	s->set("backbone",   backbone  );
	s->set("block",      block     );
	s->set("cover",      cover     );
	s->set("condition",  condition );
	s->set("congruence", congruence);
	s->set("decompose",  decompose );
	s->set("elim",       elim      );
	s->set("fastelim",   elim      ); // fast elimination is BVE too
	s->set("probe",      probe     );
	s->set("probehbr",   probehbr  );
	s->set("subsume",    subsume   );
	s->set("sweep",      sweep     );
	s->set("ternary",    ternary   );
	s->set("transred",   transred  );
	s->set("vivify",     vivify    );
	s->set_state(temp);

	// iterator over the litarals to freeze
	PyObject *i_obj = PyObject_GetIter(f_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		s->freeze(l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	vector<vector<int>> dest;
	int st = s->simplify(rounds);
	s->get_dimacs(dest);

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	// creating the resulting clause set
	PyObject *dest_obj = PyList_New(dest.size());
	for (size_t i = 0; i < dest.size(); ++i) {
		PyObject *cl_obj = PyList_New(dest[i].size());

		for (size_t j = 0; j < dest[i].size(); ++j) {
			PyObject *lit_obj = pyint_from_cint(dest[i][j]);
			PyList_SetItem(cl_obj, j, lit_obj);
		}

		PyList_SetItem(dest_obj, i, cl_obj);
	}

	PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)st, dest_obj);
	Py_DECREF(dest_obj);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical300_restore(PyObject *self, PyObject *args)
{
	PyObject *s_obj;  // solver
	PyObject *m_obj;  // model for the processed formula

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &m_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	// model for the processed formula
	vector<int> pmod; int dummy_max = 0;
	if (pyiter_to_vector(m_obj, pmod, dummy_max) == false)
		return NULL;

	// model for the original formula
	std::vector<bool> omod = s->extend(pmod);

	// translating it to Python List
	PyObject *ret = PyList_New(s->vars());
	for (size_t i = 1; i < omod.size(); i++)
		PyList_SetItem(ret, i - 1, pyint_from_cint(omod[i] ? +i : -i));

	return ret;
}

//
//=============================================================================
class Cadical300Terminator : public CaDiCaL300::Terminator {
public:
	// polling signals, as the walk is not interrupted by 'longjmp'
	bool terminate() { return PyErr_CheckSignals() < 0; }
};

//
//=============================================================================
static PyObject *py_cadical300_flipbits(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	PyObject *p_obj;  // preferences (a dict or None)
	long long budget;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOOLi", &s_obj, &a_obj, &p_obj, &budget,
				&main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	if (s->get_external_propagator()) {
		PyErr_SetString(PyExc_NotImplementedError,
				"Local search does not support external propagators.");
		return NULL;
	}

	if (budget < 0) {
		PyErr_SetString(PyExc_ValueError, "non-negative budget expected");
		return NULL;
	}

	std::vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	// weighted preferences, unless the previous ones are kept
	std::vector<std::pair<int, uint64_t> > p;
	if (p_obj != Py_None) {
		if (!PyDict_Check(p_obj)) {
			PyErr_SetString(PyExc_TypeError, "dictionary expected");
			return NULL;
		}

		PyObject *l_obj, *w_obj;
		Py_ssize_t pos = 0;
		uint64_t total = 0;

		while (PyDict_Next(p_obj, &pos, &l_obj, &w_obj)) {
			if (!pyint_check(l_obj) || !pyint_check(w_obj)) {
				PyErr_SetString(PyExc_TypeError, "integer expected");
				return NULL;
			}

			int l = pyint_to_cint(l_obj);
			if (l == 0) {
				PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
				return NULL;
			}

			uint64_t w = PyLong_AsUnsignedLongLong(w_obj);
			if (PyErr_Occurred())
				return NULL;

			// costs are sums of weights
			if (w > UINT64_MAX - total) {
				PyErr_SetString(PyExc_OverflowError,
						"sum of weights does not fit 64 bits");
				return NULL;
			}

			total += w;
			p.push_back(std::make_pair(l, w));

			if (abs(l) > max_var)
				max_var = abs(l);
		}
	}

	if (s->vars() < max_var)
		s->resize(max_var);

	Cadical300Terminator terminator;
	if (main_thread)
		s->connect_terminator(&terminator);

	std::vector<int> model;
	uint64_t cost;

	bool res = s->flip_bits(a, p_obj == Py_None ? NULL : &p, budget, model,
			cost);

	if (main_thread)
		s->disconnect_terminator();

	if (PyErr_Occurred())
		return NULL;

	if (!res)
		return Py_BuildValue("OO", Py_None, Py_None);

	PyObject *m_obj = vector_to_pylist(model);
	if (m_obj == NULL)
		return NULL;

	return Py_BuildValue("NK", m_obj, (unsigned long long)cost);
}

//
//=============================================================================
static thread_local bool pycadical300_callback_failed = false;

//
//=============================================================================
static PyObject *py_cadical300_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	pycadical300_callback_failed = false;

	std::vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	if (s->vars() < max_var)
		s->resize(max_var);

	for (size_t i = 0; i < a.size(); ++i)
		s->assume(a[i]);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	bool res = s->solve() == 10 ? true : false;

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	if (pycadical300_callback_failed || PyErr_Occurred())
		return NULL;

	PyObject *ret = PyBool_FromLong((long)res);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical300_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	pycadical300_callback_failed = false;

	std::vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	if (s->vars() < max_var)
		s->resize(max_var);

	for (size_t i = 0; i < a.size(); ++i)
		s->assume(a[i]);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	int res = s->solve();
	res = (res == 10 ? 1 : (res == 20 ? -1 : 0));

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	if (pycadical300_callback_failed || PyErr_Occurred())
		return NULL;

	PyObject *ret = pyint_from_cint(res);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical300_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	pycadical300_callback_failed = false;
	std::vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	if (s->vars() < max_var)
		s->resize(max_var);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	std::vector<int> p;
	bool res = s->prop_check(a, p, save_phases);

	PyObject *propagated = PyList_New(p.size());
	for (int i = 0; i < p.size(); ++i) {
		int l = p[i];
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(propagated, i, lit);
	}

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	if (pycadical300_callback_failed || PyErr_Occurred())
		return NULL;

	PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
	Py_DECREF(propagated);

	return ret;
}

//
//=============================================================================
static PyObject *py_cadical300_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	std::vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	if (s->vars() < max_var)
		s->resize(max_var);

	for (size_t i = 0; i < p.size(); ++i)
		s->phase(p[i]);

	Py_RETURN_NONE;
}


//
//=============================================================================
static PyObject *py_cadical300_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->limit("conflicts", (int)budget);
	else
		s->limit("conflicts", -1);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_dbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->limit("decisions", (int)budget);
	else
		s->limit("decisions", -1);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	int size = (int)PyList_Size(a_obj);

	vector<int> c;
	for (int i = 0; i < size; ++i) {
		PyObject *l_obj = PyList_GetItem(a_obj, i);
		int l = pyint_to_cint(l_obj);

		if (s->vars() < abs(l))
			s->resize(abs(l));

		if (s->failed(l))
			c.push_back(l);
	}

	PyObject *core = PyList_New(c.size());
	for (size_t i = 0; i < c.size(); ++i) {
		PyObject *lit = pyint_from_cint(c[i]);
		PyList_SetItem(core, i, lit);
	}

	if (c.size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	int maxvar = s->vars();
	if (maxvar) {
		PyObject *model = PyList_New(maxvar);
		for (int i = 1; i <= maxvar; ++i) {
			int l = s->val(i) > 0 ? i : -i;

			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_dec_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int top;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &top))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	// declaring a variable also protects it from being grabbed by BVA;
	// note that this resets the solver to its steady state, i.e. it must
	// not be called while a model or an unsatisfiable core is still needed
	if (top > s->vars())
		s->declare_more_variables(top - s->vars());

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->vars();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical300_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->irredundant() + s->redundant();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_cadical300_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (p_obj != Py_None)
		PyFile_DecUseCount((PyFileObject *)p_obj);
#else
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (p_obj != Py_None)
		Py_DECREF(p_obj);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->restarts(),
		"conflicts", (Py_ssize_t)s->conflicts(),
		"decisions", (Py_ssize_t)s->decisions(),
		"propagations", (Py_ssize_t)s->propagations()
	);
}

//
//=============================================================================
class PyExternalPropagator300 : public CaDiCaL300::ExternalPropagator {
private:
	PyObject *py_prop;
	// cached methods of the propagator (NULL if missing)
	PyObject *m_assign, *m_level, *m_backtrack, *m_check, *m_decide;
	PyObject *m_propagate, *m_reason, *m_add, *m_has;
	std::vector<char> observed; // variables observed by the propagator
	std::vector<int> provide_reason_queue;
	std::vector<int> add_clause_queue;
	std::vector<int> propagations_queue;
	std::vector<PyObject*> reason_clauses; // if propagate_gives_reason = true
	std::vector<PyObject*> ext_clauses; // if multi_clause = true
	// propagate() is called repeatedly until it reaches its fixpoint:
	// did its last call return literals, and has the propagator been
	// notified of anything since then?
	bool pyprop_batch;
	bool pyprop_events;
public:
	bool passive;
	bool enable;
	bool disable;
	int zero_level;
	bool combined_has_clause;
	bool multi_clause;
	bool propagate_gives_reason;
	PyExternalPropagator300 (PyObject *py_propagator) {
		if (PyErr_Occurred()) {
			PyErr_Print();
		}
		py_prop = py_propagator;
		passive = enable = disable = false;
		zero_level = true;
		combined_has_clause = true;
		multi_clause = false;
		propagate_gives_reason = false;
		pyprop_batch = pyprop_events = false;
		pycadical300_callback_failed = false;
		pyprop_cache();
	}

	// get a method of the python propagator; NULL if it is missing
	PyObject *pyprop_method(const char *name) {
		PyObject *meth = PyObject_GetAttrString(py_prop, name);
		if (meth == NULL)
			PyErr_Clear();
		return meth;
	}
	// cache all the methods, so that they are not looked up by name in
	// every single callback (which is expensive)
	void pyprop_cache() {
		m_assign    = pyprop_method("on_assignment");
		m_level     = pyprop_method("on_new_level");
		m_backtrack = pyprop_method("on_backtrack");
		m_check     = pyprop_method("check_model");
		m_decide    = pyprop_method("decide");
		m_propagate = pyprop_method("propagate");
		m_reason    = pyprop_method("provide_reason");
		m_add       = pyprop_method("add_clause");
		m_has       = pyprop_method("has_clause");
	}
	// release the cached methods
	void pyprop_uncache() {
		Py_CLEAR(m_assign); Py_CLEAR(m_level); Py_CLEAR(m_backtrack);
		Py_CLEAR(m_check); Py_CLEAR(m_decide); Py_CLEAR(m_propagate);
		Py_CLEAR(m_reason); Py_CLEAR(m_add); Py_CLEAR(m_has);
	}
	// call a cached method with up to two arguments; if the method is
	// missing, it is called by name, which reports the error as before
	PyObject *pyprop_call(PyObject *meth, const char *name,
			PyObject *arg1 = NULL, PyObject *arg2 = NULL) {
		if (meth != NULL)
			return PyObject_CallFunctionObjArgs(meth, arg1, arg2, NULL);

		PyObject *pyname = PyUnicode_FromString(name);
		if (pyname == NULL)
			return NULL;
		PyObject *res = PyObject_CallMethodObjArgs(py_prop, pyname, arg1, arg2, NULL);
		Py_DECREF(pyname);
		return res;
	}
	// call a cached method with integer arguments
	PyObject *pyprop_call_int(PyObject *meth, const char *name, int a1) {
		PyObject *arg1 = PyLong_FromLong(a1);
		if (arg1 == NULL)
			return NULL;
		PyObject *res = pyprop_call(meth, name, arg1);
		Py_DECREF(arg1);
		return res;
	}
	PyObject *pyprop_call_int(PyObject *meth, const char *name, int a1, int a2) {
		PyObject *arg1 = PyLong_FromLong(a1), *arg2 = PyLong_FromLong(a2);
		if (arg1 == NULL || arg2 == NULL) {
			Py_XDECREF(arg1); Py_XDECREF(arg2);
			return NULL;
		}
		PyObject *res = pyprop_call(meth, name, arg1, arg2);
		Py_DECREF(arg1); Py_DECREF(arg2);
		return res;
	}

	// dereference the python propagator
	bool pyprop_delete() {
		if (py_prop == NULL) {
			return false;
		}
		pyprop_uncache();
		Py_DECREF(py_prop);
		py_prop = NULL;
		return true;
	}
	// check if a python propagator is attached
	bool pyprop_has() {
		if (py_prop == NULL) {
			return false;
		}
		return true;
	}
	// attach a python propagator (for use if we later want to implement something that
	// allows us to detach and reattach propagators on the fly)
	bool pyprop_reattach(PyObject *py_propagator) {
		if (py_prop == NULL) {
			pyprop_delete();
		}
		pyprop_uncache();
		py_prop = py_propagator;
		pyprop_cache();
		return true; // TODO add error checking
	}
	// Notify the propagator about assignments to observed variables.
	// The notification is not necessarily eager. It usually happens before
	// the call of propagator callbacks and when a driving clause is leading
	// to an assignment.
	//
	// keep track of the variables observed by the python propagator;
	// CaDiCaL may notify a fixed literal of a variable that is not
	// observed: when compacting, all fixed variables are merged into
	// the first fixed one, which then represents the observed ones too
	// (see 'compact.cpp' and 'notify_assignments()' in CaDiCaL)
	void set_observed(int var, bool val) {
		var = abs(var);
		if (var >= (int)observed.size())
			observed.resize(var + 1, 0);
		observed[var] = val;
	}
	void reset_observed() {
		observed.clear();
	}
	bool is_observed(int lit) {
		int var = abs(lit);
		return var < (int)observed.size() && observed[var];
	}
	void notify_assignment (const std::vector<int> &lits) {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return;
		}

		if (!zero_level && passive)
			return;

		for (size_t i = 0; i < lits.size(); ++i) {
			int lit = lits[i];
			int is_fixed = zero_level ? 1 : 0;

			// an unobserved (fixed) literal is a renamed duplicate of
			// assignments notified earlier, so we skip it
			if (!is_observed(lit))
				continue;

			pyprop_events = true;
			PyObject *status = pyprop_call_int(m_assign, "on_assignment", lit, is_fixed);
			if (status == NULL) {
				pycadical300_callback_failed = true;
				return;
			}
			Py_DECREF(status);
		}
	}
	void notify_new_decision_level () {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return;
		}

		if (enable && zero_level) {
			/* enabling at level 0 only! */
			passive = false;
			enable  = false;
		}

		zero_level = false;

		if (passive)
			return;

		pyprop_events = true;
		PyObject *status = pyprop_call(m_level, "on_new_level");
		if (status == NULL) {
			pycadical300_callback_failed = true;
			return;
		}
		Py_DECREF(status);
	}
	void notify_backtrack (size_t new_level) {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return;
		}

		if (!passive) {
			propagations_queue.clear(); // we need to clear propagation
						    // queue when backtracking!

			pyprop_events = true;
			PyObject *status = pyprop_call_int(m_backtrack, "on_backtrack", (int)new_level);
			if (status == NULL) {
				pycadical300_callback_failed = true;
				return;
			}
			Py_DECREF(status);
		}

		zero_level = (new_level == 0);

		if (disable && zero_level) {
			/* disable at level 0 only! */
			passive = true;
			disable = false;
		}
	}

	// Check by the external propagator the found complete solution (after
	// solution reconstruction). If it returns false, the propagator must
	// provide an external clause during the next callback.
	//
	bool cb_check_found_model (const std::vector<int> &model) {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return true;
		}

		// convert to python list
		PyObject *pylist = vector_to_pylist(model);

		if (pylist == NULL) {
			PyErr_SetString(PyExc_RuntimeError, "Could not convert from vector to python list.");
			return false;
		}
		PyObject *status = pyprop_call(m_check, "check_model", pylist);
		if (status == NULL) {
			Py_DECREF(pylist);
			pycadical300_callback_failed = true;
			return true;
		}
		int res = PyObject_IsTrue(status);
		if (res == -1) {
			Py_DECREF(pylist);
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Error converting check_model return to C boolean");
			return false;
		}
		Py_DECREF(pylist);
		Py_DECREF(status);
		return res;
	}

	// Ask the external propagator for the next decision literal. If it
	// returns 0, the solver makes its own choice.
	//
	int cb_decide () {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return 0;
		}

		if (passive)
			return 0;

		PyObject *status = pyprop_call(m_decide, "decide");
		if (status == NULL) {
			pycadical300_callback_failed = true;
			return 0;
		}
		int result = pyint_to_cint(status);

		if (PyErr_Occurred() != NULL) {
			Py_DECREF(status);
			pycadical300_callback_failed = true;
			return 0;
		}
		Py_DECREF(status);
		return result;
	}

	// Ask the external propagator if there is an external propagation to make
	// under the current assignment. It returns either a literal to be
	// propagated or 0, indicating that there is no external propagation under
	// the current assignment.
	//
	int cb_propagate () {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return 0;
		}

		if (!zero_level && passive)
			return 0;

		int res = 0;
		// if propagate gives reason, we use reason_clauses queue
		if (propagate_gives_reason) {
			// if queue is empty
			if (reason_clauses.empty()) {
				// call python method
				PyObject *status = pyprop_call(m_propagate, "propagate");
				if (status == NULL) {
					pycadical300_callback_failed = true;
					return 0;
				}

				// put into queue
				//check if the list is empty
				if (PyList_Check(status)) {
					if (PyList_GET_SIZE(status) > 0) {
						bool succ = pyiter_to_pyitervector(status, reason_clauses);
						if (!succ) {
							PyErr_SetString(PyExc_RuntimeError, "Could not convert return value of 'propagate' to vector.");
							Py_DECREF(status);
							pycadical300_callback_failed = true;
							return 0;
						}
						reverse(reason_clauses.begin(), reason_clauses.end());
					}
				} else {
					Py_DECREF(status);
					PyErr_SetString(PyExc_TypeError, "Python method 'provide reason' did not give a list return value.");
					pycadical300_callback_failed = true;
					return 0;
				}
				Py_DECREF(status);
			}
			if (!reason_clauses.empty()) {
				// get item from queue
				PyObject *sel = *reason_clauses.rbegin();
				// pop item
				reason_clauses.pop_back();
				// get first literal and put all values into add_reason_queue
				provide_reason_queue.clear();
				if (!PyList_Check(sel)) {
					PyErr_SetString(PyExc_TypeError, "'propagate' gave something that isn't a pylist.");
					Py_DECREF(sel);
					pycadical300_callback_failed = true;
					return 0;
				}
				int plist_size = PyList_GET_SIZE(sel);
				if (plist_size < 1) {
					PyErr_SetString(PyExc_ValueError, "Propagate gave an empty reason clause.");
					Py_DECREF(sel);
					pycadical300_callback_failed = true;
					return 0;
				}
				PyObject *plit = PyList_GET_ITEM(sel, 0); // get first item
				if (!pyint_check(plit)) {
					PyErr_SetString(PyExc_ValueError, "Propagate has a non-integer in its clauses.");
					Py_DECREF(sel);
					pycadical300_callback_failed = true;
					return 0;
				}
				res = pyint_to_cint(plit);
				provide_reason_queue.reserve(plist_size);
				for (int i = plist_size-1; i > 0; i--) {
					plit = PyList_GET_ITEM(sel, i); // get item
					if (!pyint_check(plit)) {
						PyErr_SetString(PyExc_ValueError, "Propagate has a non-integer in its clauses.");
						Py_DECREF(sel);
						pycadical300_callback_failed = true;
						return 0;
					}
					provide_reason_queue.push_back(pyint_to_cint(plit)); // push
				}
				provide_reason_queue.push_back(res);
			}

			return res;
		}
		// if queue is empty
		if (propagations_queue.empty()) {
			// the previous batch is used up: the propagator is called
			// again, so that it reaches its fixpoint before the solver
			// makes a decision; this is done only if it has been notified
			// of something since then, as otherwise it has nothing new to
			// say (this also prevents infinite loops on a propagator that
			// returns already satisfied literals over and over)
			if (pyprop_batch && !pyprop_events) {
				pyprop_batch = false;
				return 0;
			}

			// call python method
			pyprop_events = false;
			PyObject *status = pyprop_call(m_propagate, "propagate");
			if (status == NULL) {
				pycadical300_callback_failed = true;
				return 0;
			}
			if (propagate_gives_reason) { // get propagate to give: [[reason_clauses]] where first literal in clause is propagated

			}
			// put into queue
			int dummy_max = 0;
			//check if the list is empty
			if (PyList_Check(status)) {
				if (PyList_GET_SIZE(status) > 0) {
					pyiter_to_vector(status, propagations_queue, dummy_max);
					reverse(propagations_queue.begin(), propagations_queue.end());
				}
			} else {
				Py_DECREF(status);
				PyErr_SetString(PyExc_TypeError, "Python method 'propagate' did not give a list return value.");
				pycadical300_callback_failed = true;
				return 0;
			}
			Py_DECREF(status);

			pyprop_batch = !propagations_queue.empty();
		}
		if (!propagations_queue.empty()) {
			// get item from queue
			res = *propagations_queue.rbegin();
			// pop item
			propagations_queue.pop_back();
		}

		return res;
	}

	// Ask the external propagator for the reason clause of a previous
	// external propagation step (done by cb_propagate). The clause must be
	// added literal-by-literal closed with a 0. Further, the clause must
	// contain the propagated literal.
	//
	int cb_add_reason_clause_lit (int propagated_lit) {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return 0;
		}

		if (!zero_level && passive)
			return 0;

		int res = 0;
		// if queue is empty
		if (provide_reason_queue.empty()) {
			if (propagate_gives_reason) {
				// error?
				PyErr_SetString(PyExc_RuntimeError, "provide reason queue is empty, but it shouldn't be?");
				pycadical300_callback_failed = true;
				return 0;
			}
			// call python method
			PyObject *status = pyprop_call_int(m_reason, "provide_reason", propagated_lit);
			if (status == NULL) {
				pycadical300_callback_failed = true;
				return 0;
			}
			// put into queue
			int dummy_max = 0;
			//check if the list is empty
			if (PyList_Check(status)) {
				if (PyList_GET_SIZE(status) > 0) {
					pyiter_to_vector(status, provide_reason_queue, dummy_max);
				}
			} else {
				Py_DECREF(status);
				PyErr_SetString(PyExc_TypeError, "Python method 'provide reason' did not give a list return value.");
				pycadical300_callback_failed = true;
				return 0;
			}
			Py_DECREF(status);
		}
		if (!provide_reason_queue.empty()) {
			// get item from queue
			res = *provide_reason_queue.rbegin();
			// pop item
			provide_reason_queue.pop_back();
			// ensure we end with a 0
			if (provide_reason_queue.empty() && res != 0) {
				provide_reason_queue.push_back(0);
			}
		}

		return res;
	}

	// The following two functions are used to add external clauses to the
	// solver during the CDCL loop. The external clause is added
	// literal-by-literal and learned by the solver as an irredundant
	// (original) input clause. The clause can be arbitrary, but if it is
	// root-satisfied or tautology, the solver will ignore it without learning
	// it. Root-falsified literals are eagerly removed from the clause.
	// Falsified clauses trigger conflict analysis, propagating clauses
	// trigger propagation. In case chrono is 0, the solver backtracks to
	// propagate the new literal on the right decision level, otherwise it
	// potentially will be an out-of-order assignment on the current level.
	// Unit clauses always (unless root-satisfied, see above) trigger
	// backtracking (independently from the value of the chrono option and
	// independently from being falsified or satisfied or unassigned) to level
	// 0. Empty clause (or root falsified clause, see above) makes the problem
	// unsat and stops the search immediately. A literal 0 must close the
	// clause.
	//
	// The external propagator indicates that there is a clause to add.
	//
	// TODO check if this works and polish it up
	bool py_callmethod_to_vec (const char *name,std::vector<int>& outvect_int, std::vector<PyObject*>& outvect_pyobj) {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return false;
		}

		PyObject *status = pyprop_call(m_add, "add_clause");
		if (status == NULL) {
			pycadical300_callback_failed = true;
			return false;
		}
		// put into queue
		int dummy_max = 0;
		bool succ;
		if (!multi_clause) { //fill in add_clause_queue
			succ = pyiter_to_vector(status, outvect_int, dummy_max); // is a list of literals
		} else { // fill in ext_clauses
			succ = pyiter_to_pyitervector(status, outvect_pyobj); // is a list of clauses
		}
		if (!succ) {
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
			pycadical300_callback_failed = true;
			return false;
		}
		Py_DECREF(status);
		if (multi_clause) {
			if (outvect_pyobj.empty()) {
				return true;
			}
			// put a clause from outvect_pyobj into outvect_int if not empty
			PyObject *sel = *outvect_pyobj.rbegin();
			outvect_pyobj.pop_back();
			if (!pyiter_to_vector(sel, outvect_int, dummy_max)) {
				Py_DECREF(sel);
				PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
				pycadical300_callback_failed = true;
				return false;
			}
			Py_DECREF(sel);
		}
		return true;
	}
	bool cb_has_external_clause (bool &is_forgettable) {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return false;
		}

		is_forgettable = false;

		if (combined_has_clause) {
			if (!(add_clause_queue.empty())) {
				perror("Warning: calling has_external clause while clauses are still in queue");
				add_clause_queue.clear();
			}
			if ((!(ext_clauses.empty())) && multi_clause) { // add_clause_queue should be empty
									// put item from ext_clauses into add_clause_queue
				int dummy_max = 0;
				// put a clause from outvect_pyobj into outvect_int
				PyObject *sel = *ext_clauses.rbegin();
				ext_clauses.pop_back();
				if (!pyiter_to_vector(sel, add_clause_queue, dummy_max)) {
					Py_DECREF(sel);
					PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
					return false;
				}
				Py_DECREF(sel);
				// return
				return !(add_clause_queue.empty());
			}
			// query has_clause
			if (!py_callmethod_to_vec("add_clause",add_clause_queue,ext_clauses)) {
				return false;
			}
			// if no clause, return false
			// if has clause, return true
			return !(add_clause_queue.empty());
		}
		PyObject *status = pyprop_call(m_has, "has_clause");
		if (status == NULL) {
			pycadical300_callback_failed = true;
			return false;
		}
		int res = PyObject_IsTrue(status);
		if (res == -1) {
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Error converting has_clause return to C boolean");
			pycadical300_callback_failed = true;
			return false;
		}
		Py_DECREF(status);
		return res;
	}

	// The actual function called to add the external clause.
	//
	int cb_add_external_clause_lit () {
		if (PyErr_Occurred()) {
			pycadical300_callback_failed = true;
			return 0;
		}

		if (combined_has_clause) {
			int val;
			// if queue empty, return 0
			if (add_clause_queue.empty()) {
				return 0;
			}
			// else pop from queue
			val = *add_clause_queue.rbegin();
			add_clause_queue.pop_back();
			return val;
		}
		int res = 0;
		// if queue is empty
		if ((!(ext_clauses.empty())) && multi_clause && (add_clause_queue.empty())) { // first check if we have a clause queued up
											      // put item from ext_clauses into add_clause_queue
			int dummy_max = 0;
			// put a clause from outvect_pyobj into outvect_int
			PyObject *sel = *ext_clauses.rbegin();
			ext_clauses.pop_back();
			if (!pyiter_to_vector(sel, add_clause_queue, dummy_max)) {
				Py_DECREF(sel);
				PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
				pycadical300_callback_failed = true;
				return 0;
			}
			Py_DECREF(sel);
		} else if (add_clause_queue.empty()) { // otherwise, call add_clause
			if (!py_callmethod_to_vec("add_clause",add_clause_queue,ext_clauses)) { // this should already load a clause into add_clause_queue
				return 0;
			}
		}

		if (!add_clause_queue.empty()) {
			// get item from queue
			res = *add_clause_queue.rbegin();
			// pop item
			add_clause_queue.pop_back();
			// some safety if user forgets to terminate with 0
			if (add_clause_queue.empty() && res != 0) {
				add_clause_queue.push_back(0);
			}
		}

		return res;
	}
};

static PyObject *py_cadical300_pconn(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *py_prop; // should be an already initialised version of the propagator
	if (!PyArg_ParseTuple(args, "OO", &s_obj, &py_prop))
		return NULL;

	Py_INCREF(py_prop);
	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	// create C class for the external propagator
	PyExternalPropagator300 *cprop = new PyExternalPropagator300(py_prop);

	// if the propagator exposes callable has_clause(), use it to
	// distinguish between "no clause" and an actual empty external clause
	PyObject *has_clause = PyObject_GetAttrString(py_prop, "has_clause");
	if (has_clause != NULL) {
		if (PyCallable_Check(has_clause))
			cprop->combined_has_clause = false;
		Py_DECREF(has_clause);
	}
	else {
		PyErr_Clear();
	}

	// attach propagator
	s->connect_external_propagator(cprop);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_pdisconn(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	// TODO get the external propagator and Py_DECREF it (will need to extend solver.cpp with patch) - done but need to test
	PyExternalPropagator300 *cprop = (PyExternalPropagator300*)(s->get_external_propagator());
	s->disconnect_external_propagator();
	cprop->pyprop_delete();
	delete cprop;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_penable(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	// get external propagator
	PyExternalPropagator300 *cprop = (PyExternalPropagator300*)(s->get_external_propagator());

	if (cprop->zero_level || !cprop->passive) {
		// we are at level 0 => enable it now
		// alternatively, it is already active so
		// we need to turn off the flag "enable"
		cprop->passive = false;
		cprop->enable  = false;
	}
	else  // otherwise, mark as to enable in the future if currently passive
		cprop->enable = true;

	// if there was previously a flag to disable, drop it
	cprop->disable = false;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_pdisable(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	// get external propagator
	PyExternalPropagator300 *cprop = (PyExternalPropagator300*)(s->get_external_propagator());

	if (cprop->zero_level || cprop->passive) {
		// we are at level 0 => disable it now
		// alternatively, it is already passive and
		// we need to turn off the flag "disable"
		cprop->passive = true;
		cprop->disable = false;
	}
	else  // otherwise, mark as to disable in the future if currently active
		cprop->disable = true;

	// if there was previously a flag to enable, drop it
	cprop->enable = false;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_pactive(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	// get external propagator
	PyExternalPropagator300 *cprop = (PyExternalPropagator300*)(s->get_external_propagator());

	if (cprop->passive)
		Py_RETURN_FALSE;
	else
		Py_RETURN_TRUE;
}

//
//=============================================================================
static PyObject *py_cadical300_vobserve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int var;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &var))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	pycadical300_callback_failed = false;

	if (s->vars() < abs(var))
		s->resize(abs(var));

	// marking the variable first, as its fixed value
	// may be notified from within add_observed_var()
	PyExternalPropagator300 *cprop = (PyExternalPropagator300 *)(s->get_external_propagator());
	if (cprop)
		cprop->set_observed(var, true);

	s->add_observed_var(var);

	if (pycadical300_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_vignore(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int var;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &var))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	pycadical300_callback_failed = false;

	s->remove_observed_var(var);

	PyExternalPropagator300 *cprop = (PyExternalPropagator300 *)(s->get_external_propagator());
	if (cprop)
		cprop->set_observed(var, false);

	if (pycadical300_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_vreset(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);
	pycadical300_callback_failed = false;

	s->reset_observed_vars();

	PyExternalPropagator300 *cprop = (PyExternalPropagator300 *)(s->get_external_propagator());
	if (cprop)
		cprop->reset_observed();

	if (pycadical300_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_cadical300_isdeclit(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int lit;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &lit))
		return NULL;

	// get pointer to solver
	CaDiCaL300::Solver *s = (CaDiCaL300::Solver *)pyobj_to_void(s_obj);

	if (s->vars() < abs(lit))
		s->resize(abs(lit));

	if (s->is_decision(lit))
		Py_RETURN_TRUE;
	else
		Py_RETURN_FALSE;
}
#endif  // WITH_CADICAL300

// API for Ergo
//=============================================================================
#ifdef WITH_ERGO
static thread_local bool pyergo_callback_failed = false;

// The shim reports a solver that ran out of memory (or of clause references)
// through its return value; as for the Minisat-family solvers, this becomes
// a Python MemoryError.
#define PYERGO_CHECK_OOM(res) \
	if ((res) == ERGO_SHIM_NOMEM) { \
		PyErr_Format(PyExc_MemoryError, \
			"Solver ran out of addressable memory (%s)", \
			ergo_shim_nomem_msg()); \
		return NULL; \
	}

//
//=============================================================================
static inline bool ergo_iterate(PyObject *obj, vector<int>& v, int& max_var)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push_back(ergo_shim_lit(l));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_ergo_new(PyObject *self, PyObject *args)
{
	struct ergo *s = ergo_new();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

//
//=============================================================================
static PyObject *py_ergo_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	ergo_set_start(s, (bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	vector<int> c;
	c.reserve(4); // most SAT clauses fit without repeated vector growth
	int max_var = -1;

	if (ergo_iterate(c_obj, c, max_var) == false)
		return NULL;

	int res = ergo_shim_add_cl(s, c.empty() ? NULL : &c[0], (int)c.size(), max_var);
	PYERGO_CHECK_OOM(res);

	PyObject *ret = PyBool_FromLong((long)res);
	return ret;
}

//
//=============================================================================
static PyObject *py_ergo_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			ergo_shim_untrap();
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	pyergo_callback_failed = false;
	int res = ergo_shim_solve(s, a.empty() ? NULL : &a[0], (int)a.size());

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PYERGO_CHECK_OOM(res);

	if (pyergo_callback_failed || PyErr_Occurred())
		return NULL;

	PyObject *ret = PyBool_FromLong((long)res);
	return ret;
}

//
//=============================================================================
static PyObject *py_ergo_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	if (expect_interrupt && ergo_get_propagator(s) != NULL) {
		PyErr_SetString(PyExc_NotImplementedError,
				"Interruptible solving with an external propagator is unsupported");
		return NULL;
	}

	pyergo_callback_failed = false;
	int res = 0;

	if (expect_interrupt == 0) {
		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				ergo_shim_untrap();
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		res = ergo_shim_solve_lim(s, a.empty() ? NULL : &a[0], (int)a.size());

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);
	}
	else {
		Py_BEGIN_ALLOW_THREADS
		res = ergo_shim_solve_lim(s, a.empty() ? NULL : &a[0], (int)a.size());
		Py_END_ALLOW_THREADS
	}

	PYERGO_CHECK_OOM(res);

	if (pyergo_callback_failed || PyErr_Occurred())
		return NULL;

	if (res)
		return PyBool_FromLong((long)(res == 1));

	Py_RETURN_NONE;  // return Python's None if lundef
}

//
//=============================================================================
static PyObject *py_ergo_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	vector<int> a;
	int max_var = -1;

	if (pyiter_to_vector(a_obj, a, max_var) == false)
		return NULL;

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			ergo_shim_untrap();
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	pyergo_callback_failed = false;
	int *prop = NULL;
	int prop_n = 0;
	int res = ergo_shim_prop_check(s, a.empty() ? NULL : &a[0], (int)a.size(),
			save_phases, &prop, &prop_n);

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PYERGO_CHECK_OOM(res);  // nothing was returned in prop

	if (pyergo_callback_failed || PyErr_Occurred()) {
		free(prop);
		return NULL;
	}

	PyObject *propagated = PyList_New(prop_n);
	for (int i = 0; i < prop_n; ++i) {
		PyObject *lit = pyint_from_cint(prop[i]);
		PyList_SetItem(propagated, i, lit);
	}
	free(prop);

	PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
	Py_DECREF(propagated);

	return ret;
}

//
//=============================================================================
static PyObject *py_ergo_apply_jw(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	ergo_set_jwmode((struct ergo *)pyobj_to_void(s_obj));

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals
	int hard = 0;

	if (!PyArg_ParseTuple(args, "OO|p", &s_obj, &p_obj, &hard))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	int res = ergo_shim_setphases(s, p.empty() ? NULL : &p[0], (int)p.size(),
			hard != 0);
	PYERGO_CHECK_OOM(res);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		ergo_set_cbudget(s, budget);
	else
		ergo_budget_off(s);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		ergo_set_pbudget(s, budget);
	else
		ergo_budget_off(s);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	ergo_interrupt(s);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	ergo_clear_interrupt(s);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	int n = ergo_shim_nconflict(s);

	PyObject *core = PyList_New(n);
	for (int i = 0; i < n; ++i) {
		PyObject *lit = pyint_from_cint(ergo_shim_conflict_at(s, i));
		PyList_SetItem(core, i, lit);
	}

	if (n) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	// ergo's model is 0-based (unlike MiniSat, there's no dummy variable 0)
	int nvars = ergo_nvars(s);

	if (nvars) {
		PyObject *model = PyList_New(nvars);
		for (int i = 0; i < nvars; ++i) {
			int v = ergo_shim_model_at(s, i);
			int l = (i + 1) * (v == 1 ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	int nof_vars = ergo_nvars(s);

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_ergo_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	size_t nof_cls = ergo_nclauses(s);

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_ergo_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	struct ergo *s = (struct ergo *)PyCObject_AsVoidPtr(s_obj);

	FILE *ergo_trace_fp = PyFile_AsFile(p_obj);

	ergo_set_proof(s, ergo_trace_fp);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	struct ergo *s = (struct ergo *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	FILE *ergo_trace_fp = fdopen(fd, "w+");
	if (ergo_trace_fp == NULL) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(ergo_trace_fp);
	ergo_set_proof(s, ergo_trace_fp);
	Py_INCREF(p_obj);
#endif

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)ergo_trace_fp);
}

//
//=============================================================================
static PyObject *py_ergo_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	// the proof stream belongs to python, which closes it; ergo_delete()
	// deliberately leaves it alone
	if (p_obj != Py_None) {
#if PY_MAJOR_VERSION < 3
		PyFile_DecUseCount((PyFileObject *)p_obj);
#else
		Py_DECREF(p_obj);
#endif
	}

	ergo_delete(s);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)ergo_nstarts(s),
		"conflicts", (Py_ssize_t)ergo_nconflicts(s),
		"decisions", (Py_ssize_t)ergo_ndecisions(s),
		"propagations", (Py_ssize_t)ergo_npropagations(s)
	);
}

// ergo's parameters
//=============================================================================
#define ERGO_OPTS(type) \
	const struct { const char *name; void (*set)(struct ergo *, type); }

static ERGO_OPTS(double) ergo_opts_d[] = {
	{ "cla-decay",       ergo_shim_set_cla_decay       },
	{ "var-decay",       ergo_shim_set_var_decay       },
	{ "restart-inc",     ergo_shim_set_restart_inc     },
	{ "reduce-by",       ergo_shim_set_reduce_by       }
};

static ERGO_OPTS(int) ergo_opts_i[] = {
	{ "restart-first",   ergo_shim_set_restart_first   },
	{ "min-learnts",     ergo_shim_set_min_learnts     },
	{ "ccmin-mode",      ergo_shim_set_ccmin_mode      },
	{ "phase-saving",    ergo_shim_set_phase_saving    },
	{ "lbd-assump",      ergo_shim_set_lbd_assump      }
};

static ERGO_OPTS(bool) ergo_opts_b[] = {
	{ "keep-bin",        ergo_shim_set_keep_bin        },
	{ "lcm",             ergo_shim_set_lcm             },
	{ "keep-active",     ergo_shim_set_keep_active     },
	{ "force-unsat",     ergo_shim_set_force_unsat     },
	{ "glucose-bump",    ergo_shim_set_glucose_bump    },
	{ "chrono",          ergo_shim_set_chrono          }
};

static ERGO_OPTS(int64_t) ergo_opts_l[] = {
	{ "adapt-at",        ergo_shim_set_adapt_at        }
};

static ERGO_OPTS(const char *) ergo_opts_s[] = {
	{ "restart-policy",  ergo_shim_set_restart_policy  },
	{ "jw-mode",         ergo_shim_set_jw_mode         },
	{ "reducedb-policy", ergo_shim_set_reducedb_policy },
	{ "emulate",         ergo_shim_set_emulate         }
};

//
//=============================================================================
#define ERGO_SET(opts, fmt, ctype) \
	for (size_t i = 0; i < sizeof(opts) / sizeof(*opts); ++i) \
		if (!strcmp(name, opts[i].name)) { \
			ctype val; \
			if (!PyArg_Parse(v_obj, fmt, &val)) \
				return NULL; \
			opts[i].set(s, val); \
			Py_RETURN_NONE; \
		}

//
//=============================================================================
static PyObject *py_ergo_set(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;
	const char *name;

	if (!PyArg_ParseTuple(args, "OsO", &s_obj, &name, &v_obj))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	// 'adapt-at' takes a conflict count or the string "never", the way
	// ergo's own --adapt-at does; everything else is a plain value
	if (!strcmp(name, "adapt-at") && PyUnicode_Check(v_obj)) {
		const char *val = PyUnicode_AsUTF8(v_obj);

		if (val == NULL)
			return NULL;

		if (strcmp(val, "never")) {
			PyErr_Format(SATError, "Unknown value for 'adapt-at': '%s'", val);
			return NULL;
		}

		ergo_shim_set_adapt_at(s, -1);
		Py_RETURN_NONE;
	}

	ERGO_SET(ergo_opts_d, "d", double)
	ERGO_SET(ergo_opts_i, "i", int)
	ERGO_SET(ergo_opts_b, "i", int)
	ERGO_SET(ergo_opts_l, "L", long long)
	ERGO_SET(ergo_opts_s, "s", const char *)

	PyErr_Format(SATError, "Unknown parameter: '%s'", name);
	return NULL;
}

//
//=============================================================================
static PyObject *py_ergo_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	int res = ergo_shim_setacts(s, vars.empty() ? NULL : &vars[0],
	                               acts.empty() ? NULL : &acts[0], (int)vars.size());
	PYERGO_CHECK_OOM(res);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	vector<int> vars;
	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		ergo_shim_getacts(s, &vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
class PyExternalPropagatorErgo {
private:
	PyObject *py_prop;
	// cached methods of the propagator (NULL if missing)
	PyObject *m_assign, *m_level, *m_backtrack, *m_check, *m_decide;
	PyObject *m_propagate, *m_reason, *m_add, *m_has;
	std::vector<int> propagate_queue; // reversed: pop_back() drains front-to-back
	std::vector<int> reason_queue;
	int  reason_lit_for;              // which propagated_lit reason_queue answers; 0 = stale
	std::vector<int> clause_queue;
	// propagate() is called repeatedly until it reaches its fixpoint:
	// did its last call return literals, and has the propagator been
	// notified of anything since then?
	bool pyprop_batch;
	bool pyprop_events;

public:
	bool passive;
	bool enable;
	bool disable;
	bool zero_level;
	bool combined_has_clause; // true iff the propagator has no has_clause() method

	PyExternalPropagatorErgo(PyObject *p) :
			py_prop(p), reason_lit_for(0), pyprop_batch(false),
			pyprop_events(false), passive(false), enable(false),
			disable(false), zero_level(true), combined_has_clause(true) {
		pyprop_cache();
	}

	~PyExternalPropagatorErgo() {
		pyprop_uncache();
		Py_XDECREF(py_prop);
	}

	// get a method of the python propagator; NULL if it is missing
	PyObject *pyprop_method(const char *name) {
		PyObject *meth = PyObject_GetAttrString(py_prop, name);
		if (meth == NULL)
			PyErr_Clear();
		return meth;
	}
	// cache all the methods, so that they are not looked up by name in
	// every single callback (which is expensive)
	void pyprop_cache() {
		m_assign    = pyprop_method("on_assignment");
		m_level     = pyprop_method("on_new_level");
		m_backtrack = pyprop_method("on_backtrack");
		m_check     = pyprop_method("check_model");
		m_decide    = pyprop_method("decide");
		m_propagate = pyprop_method("propagate");
		m_reason    = pyprop_method("provide_reason");
		m_add       = pyprop_method("add_clause");
		m_has       = pyprop_method("has_clause");
	}
	// release the cached methods
	void pyprop_uncache() {
		Py_CLEAR(m_assign); Py_CLEAR(m_level); Py_CLEAR(m_backtrack);
		Py_CLEAR(m_check); Py_CLEAR(m_decide); Py_CLEAR(m_propagate);
		Py_CLEAR(m_reason); Py_CLEAR(m_add); Py_CLEAR(m_has);
	}
	// call a cached method with up to two arguments; if the method is
	// missing, it is called by name, which reports the error as before
	PyObject *pyprop_call(PyObject *meth, const char *name,
			PyObject *arg1 = NULL, PyObject *arg2 = NULL) {
		if (meth != NULL)
			return PyObject_CallFunctionObjArgs(meth, arg1, arg2, NULL);

		PyObject *pyname = PyUnicode_FromString(name);
		if (pyname == NULL)
			return NULL;
		PyObject *res = PyObject_CallMethodObjArgs(py_prop, pyname, arg1, arg2, NULL);
		Py_DECREF(pyname);
		return res;
	}
	// call a cached method with integer arguments
	PyObject *pyprop_call_int(PyObject *meth, const char *name, int a1) {
		PyObject *arg1 = PyLong_FromLong(a1);
		if (arg1 == NULL)
			return NULL;
		PyObject *res = pyprop_call(meth, name, arg1);
		Py_DECREF(arg1);
		return res;
	}
	PyObject *pyprop_call_int(PyObject *meth, const char *name, int a1, int a2) {
		PyObject *arg1 = PyLong_FromLong(a1), *arg2 = PyLong_FromLong(a2);
		if (arg1 == NULL || arg2 == NULL) {
			Py_XDECREF(arg1); Py_XDECREF(arg2);
			return NULL;
		}
		PyObject *res = pyprop_call(meth, name, arg1, arg2);
		Py_DECREF(arg1); Py_DECREF(arg2);
		return res;
	}

	static void notify_assignment(void *ctx, const int *lits, int n) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		if (pyergo_callback_failed) return;
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return; }
		if (!p->zero_level && p->passive) return;

		for (int i = 0; i < n; ++i) {
			p->pyprop_events = true;
			PyObject *status = p->pyprop_call_int(p->m_assign, "on_assignment",
					lits[i], p->zero_level ? 1 : 0);
			if (status == NULL) { pyergo_callback_failed = true; return; }
			Py_DECREF(status);
		}
	}

	static void notify_new_decision_level(void *ctx) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		if (pyergo_callback_failed) return;
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return; }

		if (p->enable && p->zero_level) {
			// enabling only takes effect at decision level 0
			p->passive = false;
			p->enable  = false;
		}
		p->zero_level = false;
		if (p->passive) return;

		p->pyprop_events = true;
		PyObject *status = p->pyprop_call(p->m_level, "on_new_level");
		if (status == NULL) { pyergo_callback_failed = true; return; }
		Py_DECREF(status);
	}

	static void notify_backtrack(void *ctx, int new_level) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		if (pyergo_callback_failed) return;
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return; }

		// stale queues from before the backtrack must never leak forward
		p->propagate_queue.clear();
		p->reason_lit_for = 0;

		if (!p->passive) {
			p->pyprop_events = true;
			PyObject *status = p->pyprop_call_int(p->m_backtrack, "on_backtrack", new_level);
			if (status == NULL) { pyergo_callback_failed = true; return; }
			Py_DECREF(status);
		}

		p->zero_level = (new_level == 0);
		if (p->disable && p->zero_level) {
			// disabling only takes effect at decision level 0
			p->passive = true;
			p->disable = false;
		}
	}

	static int cb_decide(void *ctx) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		if (pyergo_callback_failed) return 0;
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return 0; }
		if (p->passive) return 0;

		PyObject *status = p->pyprop_call(p->m_decide, "decide");
		if (status == NULL) { pyergo_callback_failed = true; return 0; }
		int res = pyint_to_cint(status);
		Py_DECREF(status);
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return 0; }
		return res;
	}

	static int cb_propagate(void *ctx) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		if (pyergo_callback_failed) return 0;
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return 0; }
		if (!p->zero_level && p->passive) return 0;

		if (p->propagate_queue.empty()) {
			// the previous batch is used up: the propagator is called again
			// only if it has been notified of something since then, as
			// otherwise it has nothing new to say (this also prevents
			// infinite loops on a propagator that returns already satisfied
			// literals over and over)
			if (p->pyprop_batch && !p->pyprop_events) {
				p->pyprop_batch = false;
				return 0;
			}

			p->pyprop_events = false;
			PyObject *status = p->pyprop_call(p->m_propagate, "propagate");
			if (status == NULL) { pyergo_callback_failed = true; return 0; }

			int max_var = 0;
			bool ok = pyiter_to_vector(status, p->propagate_queue, max_var);
			Py_DECREF(status);
			if (!ok) { pyergo_callback_failed = true; return 0; }

			reverse(p->propagate_queue.begin(), p->propagate_queue.end());
			p->pyprop_batch = !p->propagate_queue.empty();
		}
		if (p->propagate_queue.empty())
			return 0;

		int res = *p->propagate_queue.rbegin();
		p->propagate_queue.pop_back();
		return res;
	}

	static int cb_add_reason_clause_lit(void *ctx, int propagated_lit) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		if (pyergo_callback_failed) return 0;
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return 0; }

		if (p->reason_lit_for != propagated_lit) {
			p->reason_lit_for = propagated_lit;
			p->reason_queue.clear();

			PyObject *status = p->pyprop_call_int(p->m_reason, "provide_reason", propagated_lit);
			if (status == NULL) { pyergo_callback_failed = true; return 0; }

			int max_var = 0;
			bool ok = pyiter_to_vector(status, p->reason_queue, max_var);
			Py_DECREF(status);
			if (!ok) { pyergo_callback_failed = true; return 0; }

			reverse(p->reason_queue.begin(), p->reason_queue.end());
		}
		if (p->reason_queue.empty())
			return 0;

		int res = *p->reason_queue.rbegin();
		p->reason_queue.pop_back();
		return res;
	}

	// fills clause_queue (reversed) from a Python iterable of ints and
	// returns whether the conversion succeeded -- shared by both branches
	// of cb_has_external_clause() below
	bool fill_clause_from(PyObject *status) {
		clause_queue.clear();
		int max_var = 0;
		bool ok = pyiter_to_vector(status, clause_queue, max_var);
		if (ok)
			reverse(clause_queue.begin(), clause_queue.end());
		return ok;
	}

	static bool cb_has_external_clause(void *ctx, bool *is_forgettable) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		*is_forgettable = true;
		if (pyergo_callback_failed) return false;
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return false; }

		if (p->combined_has_clause) {
			// no has_clause() method: add_clause() alone must serve
			// double duty, per Propagator.add_clause()'s own doc --- []
			// here means "nothing to add", not "the empty clause"
			PyObject *status = p->pyprop_call(p->m_add, "add_clause");
			if (status == NULL) { pyergo_callback_failed = true; return false; }
			bool ok = p->fill_clause_from(status);
			Py_DECREF(status);
			if (!ok) { pyergo_callback_failed = true; return false; }
			return !p->clause_queue.empty();
		}

		PyObject *status = p->pyprop_call(p->m_has, "has_clause");
		if (status == NULL) { pyergo_callback_failed = true; return false; }
		int has = PyObject_IsTrue(status);
		Py_DECREF(status);
		if (has == -1) { pyergo_callback_failed = true; return false; }
		if (has == 0)
			return false;

		// has_clause() said yes -- add_clause() now means the actual
		// clause, [] included (the genuine empty clause, i.e. UNSAT)
		PyObject *cl = p->pyprop_call(p->m_add, "add_clause");
		if (cl == NULL) { pyergo_callback_failed = true; return false; }
		bool ok = p->fill_clause_from(cl);
		Py_DECREF(cl);
		if (!ok) { pyergo_callback_failed = true; return false; }
		return true;
	}

	static int cb_add_external_clause_lit(void *ctx) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		if (p->clause_queue.empty())
			return 0;

		int res = *p->clause_queue.rbegin();
		p->clause_queue.pop_back();
		return res;
	}

	static bool cb_check_found_model(void *ctx, const int *model, int n) {
		PyExternalPropagatorErgo *p = (PyExternalPropagatorErgo *)ctx;
		if (pyergo_callback_failed) return true;
		if (PyErr_Occurred()) { pyergo_callback_failed = true; return true; }

		std::vector<int> v(model, model + n);
		PyObject *pylist = vector_to_pylist(v);
		if (pylist == NULL) { pyergo_callback_failed = true; return true; }

		PyObject *status = p->pyprop_call(p->m_check, "check_model", pylist);
		Py_DECREF(pylist);
		if (status == NULL) { pyergo_callback_failed = true; return true; }

		int res = PyObject_IsTrue(status);
		Py_DECREF(status);
		if (res == -1) { pyergo_callback_failed = true; return true; }
		return res == 1;
	}
};

//
//=============================================================================
static PyObject *py_ergo_pconn(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);

	Py_INCREF(p_obj);
	PyExternalPropagatorErgo *cprop = new PyExternalPropagatorErgo(p_obj);

	// if the propagator exposes callable has_clause(), use it to
	// distinguish between "no clause" and an actual empty external clause
	PyObject *has_clause = PyObject_GetAttrString(p_obj, "has_clause");
	if (has_clause != NULL) {
		if (PyCallable_Check(has_clause))
			cprop->combined_has_clause = false;
		Py_DECREF(has_clause);
	} else {
		PyErr_Clear();
	}

	bool is_lazy = false;
	PyObject *is_lazy_obj = PyObject_GetAttrString(p_obj, "is_lazy");
	if (is_lazy_obj != NULL) {
		is_lazy = (PyObject_IsTrue(is_lazy_obj) == 1);
		Py_DECREF(is_lazy_obj);
	} else {
		PyErr_Clear();
	}

	struct ergo_propagator *ep = new ergo_propagator();
	ep->ctx                        = cprop;
	ep->is_lazy                    = is_lazy;
	ep->notify_assignment          = PyExternalPropagatorErgo::notify_assignment;
	ep->notify_new_decision_level  = PyExternalPropagatorErgo::notify_new_decision_level;
	ep->notify_backtrack           = PyExternalPropagatorErgo::notify_backtrack;
	ep->cb_decide                  = PyExternalPropagatorErgo::cb_decide;
	ep->cb_propagate               = PyExternalPropagatorErgo::cb_propagate;
	ep->cb_add_reason_clause_lit   = PyExternalPropagatorErgo::cb_add_reason_clause_lit;
	ep->cb_has_external_clause     = PyExternalPropagatorErgo::cb_has_external_clause;
	ep->cb_add_external_clause_lit = PyExternalPropagatorErgo::cb_add_external_clause_lit;
	ep->cb_check_found_model       = PyExternalPropagatorErgo::cb_check_found_model;

	pyergo_callback_failed = false;
	ergo_connect_propagator(s, ep);

	if (pyergo_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_pdisconn(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	struct ergo_propagator *ep = ergo_get_propagator(s);

	pyergo_callback_failed = false;
	ergo_disconnect_propagator(s);

	if (ep != NULL) {
		delete (PyExternalPropagatorErgo *)ep->ctx;
		delete ep;
	}

	if (pyergo_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_penable(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	struct ergo_propagator *ep = ergo_get_propagator(s);

	if (ep != NULL)
		((PyExternalPropagatorErgo *)ep->ctx)->enable = true;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_pdisable(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	struct ergo_propagator *ep = ergo_get_propagator(s);

	if (ep != NULL)
		((PyExternalPropagatorErgo *)ep->ctx)->disable = true;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_pactive(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	struct ergo_propagator *ep = ergo_get_propagator(s);

	if (ep != NULL && !((PyExternalPropagatorErgo *)ep->ctx)->passive)
		Py_RETURN_TRUE;
	Py_RETURN_FALSE;
}

//
//=============================================================================
static PyObject *py_ergo_vobserve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int var;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &var))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	ergo_shim_observe_var(s, var);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_vignore(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int var;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &var))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	ergo_shim_unobserve_var(s, var);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_vreset(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	int n = ergo_nvars(s);
	for (int v = 1; v <= n; ++v)
		ergo_shim_unobserve_var(s, v);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_ergo_isdeclit(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int lit;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &lit))
		return NULL;

	struct ergo *s = (struct ergo *)pyobj_to_void(s_obj);
	bool res = ergo_is_decision(s, lit);

	return PyBool_FromLong((long)res);
}
#endif  // WITH_ERGO

// API for Gluecard 3.0
//=============================================================================
#ifdef WITH_GLUECARD30
static PyObject *py_gluecard3_new(PyObject *self, PyObject *args)
{
	Gluecard30::Solver *s = new Gluecard30::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void gluecard3_declare_vars(Gluecard30::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool gluecard3_iterate(
	PyObject *obj,
	Gluecard30::vec<Gluecard30::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? Gluecard30::mkLit(l, false) : Gluecard30::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_gluecard3_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);
	Gluecard30::vec<Gluecard30::Lit> cl;
	int max_var = -1;

	if (gluecard3_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard3_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Gluecard30)
}

//
//=============================================================================
static PyObject *py_gluecard3_add_am(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;
	int64_t rhs;

	if (!PyArg_ParseTuple(args, "OOl", &s_obj, &c_obj, &rhs))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);
	Gluecard30::vec<Gluecard30::Lit> cl;
	int max_var = -1;

	if (gluecard3_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard3_declare_vars(s, max_var);

		bool res = s->addAtMost(cl, rhs);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Gluecard30)
}

//
//=============================================================================
static PyObject *py_gluecard3_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);
	Gluecard30::vec<Gluecard30::Lit> a;
	int max_var = -1;

	if (gluecard3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard3_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Gluecard30)
}

//
//=============================================================================
static PyObject *py_gluecard3_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);
	Gluecard30::vec<Gluecard30::Lit> a;
	int max_var = -1;

	if (gluecard3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard3_declare_vars(s, max_var);

		Gluecard30::lbool res = Gluecard30::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != Gluecard30::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(Gluecard30::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(Gluecard30)
}

//
//=============================================================================
static PyObject *py_gluecard3_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);
	Gluecard30::vec<Gluecard30::Lit> a;
	int max_var = -1;

	if (gluecard3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard3_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		Gluecard30::vec<Gluecard30::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = Gluecard30::var(p[i]) * (Gluecard30::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(Gluecard30)
}

//
//=============================================================================
static PyObject *py_gluecard3_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard3_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Gluecard30)
}

//
//=============================================================================
static PyObject *py_gluecard3_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			gluecard3_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Gluecard30)
}

//
//=============================================================================
static PyObject *py_gluecard3_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_gluecard3_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_setincr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	s->setIncrementalMode();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Gluecard30::Solver *s = (Gluecard30::Solver *)PyCObject_AsVoidPtr(s_obj);

	s->certifiedOutput = PyFile_AsFile(p_obj);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	Gluecard30::Solver *s = (Gluecard30::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	s->certifiedOutput = fdopen(fd, "w+");
	if (s->certifiedOutput == 0) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(s->certifiedOutput);
	Py_INCREF(p_obj);
#endif

	s->certifiedUNSAT  = true;
	s->certifiedPyFile = (void *)p_obj;

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)s->certifiedOutput);
}

//
//=============================================================================
static PyObject *py_gluecard3_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	Gluecard30::vec<Gluecard30::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = Gluecard30::var((*c)[i]) * (Gluecard30::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	Gluecard30::vec<Gluecard30::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		Gluecard30::lbool True = Gluecard30::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_gluecard3_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard30::Solver *s = (Gluecard30::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_gluecard3_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Gluecard30::Solver *s = (Gluecard30::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (s->certifiedUNSAT == true)
		PyFile_DecUseCount((PyFileObject *)(s->certifiedPyFile));
#else
	Gluecard30::Solver *s = (Gluecard30::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (s->certifiedUNSAT == true)
		Py_DECREF((PyObject *)s->certifiedPyFile);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard3_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Gluecard30::Solver *s = (Gluecard30::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	Gluecard30::Solver *s = (Gluecard30::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_GLUECARD30

// API for Gluecard 3.0
//=============================================================================
#ifdef WITH_GLUECARD41
static PyObject *py_gluecard41_new(PyObject *self, PyObject *args)
{
	Gluecard41::Solver *s = new Gluecard41::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void gluecard41_declare_vars(Gluecard41::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool gluecard41_iterate(
	PyObject *obj,
	Gluecard41::vec<Gluecard41::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? Gluecard41::mkLit(l, false) : Gluecard41::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_gluecard41_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);
	Gluecard41::vec<Gluecard41::Lit> cl;
	int max_var = -1;

	if (gluecard41_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard41_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Gluecard41)
}

//
//=============================================================================
static PyObject *py_gluecard41_add_am(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;
	int64_t rhs;

	if (!PyArg_ParseTuple(args, "OOl", &s_obj, &c_obj, &rhs))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);
	Gluecard41::vec<Gluecard41::Lit> cl;
	int max_var = -1;

	if (gluecard41_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard41_declare_vars(s, max_var);

		bool res = s->addAtMost(cl, rhs);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Gluecard41)
}

//
//=============================================================================
static PyObject *py_gluecard41_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);
	Gluecard41::vec<Gluecard41::Lit> a;
	int max_var = -1;

	if (gluecard41_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard41_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Gluecard41)
}

//
//=============================================================================
static PyObject *py_gluecard41_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);
	Gluecard41::vec<Gluecard41::Lit> a;
	int max_var = -1;

	if (gluecard41_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard41_declare_vars(s, max_var);

		Gluecard41::lbool res = Gluecard41::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != Gluecard41::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(Gluecard41::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(Gluecard41)
}

//
//=============================================================================
static PyObject *py_gluecard41_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);
	Gluecard41::vec<Gluecard41::Lit> a;
	int max_var = -1;

	if (gluecard41_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard41_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		Gluecard41::vec<Gluecard41::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = Gluecard41::var(p[i]) * (Gluecard41::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(Gluecard41)
}

//
//=============================================================================
static PyObject *py_gluecard41_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			gluecard41_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Gluecard41)
}

//
//=============================================================================
static PyObject *py_gluecard41_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			gluecard41_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Gluecard41)
}

//
//=============================================================================
static PyObject *py_gluecard41_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_gluecard41_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_setincr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	s->setIncrementalMode();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Gluecard41::Solver *s = (Gluecard41::Solver *)PyCObject_AsVoidPtr(s_obj);

	s->certifiedOutput = PyFile_AsFile(p_obj);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	Gluecard41::Solver *s = (Gluecard41::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	s->certifiedOutput = fdopen(fd, "w+");
	if (s->certifiedOutput == 0) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(s->certifiedOutput);
	Py_INCREF(p_obj);
#endif

	s->certifiedUNSAT  = true;
	s->certifiedPyFile = (void *)p_obj;

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)s->certifiedOutput);
}

//
//=============================================================================
static PyObject *py_gluecard41_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	Gluecard41::vec<Gluecard41::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = Gluecard41::var((*c)[i]) * (Gluecard41::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	Gluecard41::vec<Gluecard41::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		Gluecard41::lbool True = Gluecard41::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_gluecard41_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Gluecard41::Solver *s = (Gluecard41::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_gluecard41_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Gluecard41::Solver *s = (Gluecard41::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (s->certifiedUNSAT == true)
		PyFile_DecUseCount((PyFileObject *)(s->certifiedPyFile));
#else
	Gluecard41::Solver *s = (Gluecard41::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (s->certifiedUNSAT == true)
		Py_DECREF((PyObject *)s->certifiedPyFile);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_gluecard41_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Gluecard41::Solver *s = (Gluecard41::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	Gluecard41::Solver *s = (Gluecard41::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_GLUECARD41

// API for Glucose 3.0
//=============================================================================
#ifdef WITH_GLUCOSE30
static PyObject *py_glucose3_new(PyObject *self, PyObject *args)
{
	Glucose30::Solver *s = new Glucose30::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void glucose3_declare_vars(Glucose30::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool glucose3_iterate(
	PyObject *obj,
	Glucose30::vec<Glucose30::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? Glucose30::mkLit(l, false) : Glucose30::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_glucose3_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);
	Glucose30::vec<Glucose30::Lit> cl;
	int max_var = -1;

	if (glucose3_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose3_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Glucose30)
}

//
//=============================================================================
static PyObject *py_glucose3_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);
	Glucose30::vec<Glucose30::Lit> a;
	int max_var = -1;

	if (glucose3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose3_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Glucose30)
}

//
//=============================================================================
static PyObject *py_glucose3_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);
	Glucose30::vec<Glucose30::Lit> a;
	int max_var = -1;

	if (glucose3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose3_declare_vars(s, max_var);

		Glucose30::lbool res = Glucose30::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != Glucose30::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(Glucose30::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(Glucose30)
}

//
//=============================================================================
static PyObject *py_glucose3_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);
	Glucose30::vec<Glucose30::Lit> a;
	int max_var = -1;

	if (glucose3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose3_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		Glucose30::vec<Glucose30::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = Glucose30::var(p[i]) * (Glucose30::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(Glucose30)
}

//
//=============================================================================
static PyObject *py_glucose3_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose3_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Glucose30)
}

//
//=============================================================================
static PyObject *py_glucose3_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			glucose3_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Glucose30)
}

//
//=============================================================================
static PyObject *py_glucose3_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_glucose3_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_setincr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	s->setIncrementalMode();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose30::Solver *s = (Glucose30::Solver *)PyCObject_AsVoidPtr(s_obj);

	s->certifiedOutput = PyFile_AsFile(p_obj);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	Glucose30::Solver *s = (Glucose30::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	s->certifiedOutput = fdopen(fd, "w+");
	if (s->certifiedOutput == 0) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(s->certifiedOutput);
	Py_INCREF(p_obj);
#endif

	s->certifiedUNSAT  = true;
	s->certifiedPyFile = (void *)p_obj;

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)s->certifiedOutput);
}

//
//=============================================================================
static PyObject *py_glucose3_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	Glucose30::vec<Glucose30::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = Glucose30::var((*c)[i]) * (Glucose30::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	Glucose30::vec<Glucose30::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		Glucose30::lbool True = Glucose30::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_glucose3_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose30::Solver *s = (Glucose30::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_glucose3_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose30::Solver *s = (Glucose30::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (s->certifiedUNSAT == true)
		PyFile_DecUseCount((PyFileObject *)(s->certifiedPyFile));
#else
	Glucose30::Solver *s = (Glucose30::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (s->certifiedUNSAT == true)
		Py_DECREF((PyObject *)s->certifiedPyFile);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose3_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose30::Solver *s = (Glucose30::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	Glucose30::Solver *s = (Glucose30::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_GLUCOSE30

// API for Glucose 4.1
//=============================================================================
#ifdef WITH_GLUCOSE41
static PyObject *py_glucose41_new(PyObject *self, PyObject *args)
{
	Glucose41::Solver *s = new Glucose41::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void glucose41_declare_vars(Glucose41::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool glucose41_iterate(
	PyObject *obj,
	Glucose41::vec<Glucose41::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? Glucose41::mkLit(l, false) : Glucose41::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_glucose41_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);
	Glucose41::vec<Glucose41::Lit> cl;
	int max_var = -1;

	if (glucose41_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose41_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Glucose41)
}

//
//=============================================================================
static PyObject *py_glucose41_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);
	Glucose41::vec<Glucose41::Lit> a;
	int max_var = -1;

	if (glucose41_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose41_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Glucose41)
}

//
//=============================================================================
static PyObject *py_glucose41_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);
	Glucose41::vec<Glucose41::Lit> a;
	int max_var = -1;

	if (glucose41_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose41_declare_vars(s, max_var);

		Glucose41::lbool res = Glucose41::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != Glucose41::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(Glucose41::toInt(res)));

		Py_RETURN_NONE; // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(Glucose41)
}

//
//=============================================================================
static PyObject *py_glucose41_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);
	Glucose41::vec<Glucose41::Lit> a;
	int max_var = -1;

	if (glucose41_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose41_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		Glucose41::vec<Glucose41::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = Glucose41::var(p[i]) * (Glucose41::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(Glucose41)
}

//
//=============================================================================
static PyObject *py_glucose41_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose41_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Glucose41)
}

//
//=============================================================================
static PyObject *py_glucose41_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			glucose41_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Glucose41)
}

//
//=============================================================================
static PyObject *py_glucose41_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_glucose41_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_setincr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	s->setIncrementalMode();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose41::Solver *s = (Glucose41::Solver *)PyCObject_AsVoidPtr(s_obj);

	s->certifiedOutput = PyFile_AsFile(p_obj);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	Glucose41::Solver *s = (Glucose41::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	s->certifiedOutput = fdopen(fd, "w+");
	if (s->certifiedOutput == 0) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(s->certifiedOutput);
	Py_INCREF(p_obj);
#endif

	s->certifiedUNSAT  = true;
	s->certifiedPyFile = (void *)p_obj;

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)s->certifiedOutput);
}

//
//=============================================================================
static PyObject *py_glucose41_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	Glucose41::vec<Glucose41::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = Glucose41::var((*c)[i]) * (Glucose41::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	Glucose41::vec<Glucose41::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		Glucose41::lbool True = Glucose41::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_glucose41_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose41::Solver *s = (Glucose41::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_glucose41_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose41::Solver *s = (Glucose41::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (s->certifiedUNSAT == true)
		PyFile_DecUseCount((PyFileObject *)(s->certifiedPyFile));
#else
	Glucose41::Solver *s = (Glucose41::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (s->certifiedUNSAT == true)
		Py_DECREF((PyObject *)s->certifiedPyFile);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose41_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose41::Solver *s = (Glucose41::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	Glucose41::Solver *s = (Glucose41::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_GLUCOSE41


// API for Glucose 4.1
//=============================================================================
#ifdef WITH_GLUCOSE421
static PyObject *py_glucose421_new(PyObject *self, PyObject *args)
{
	Glucose421::Solver *s = new Glucose421::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}
	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void glucose421_declare_vars(Glucose421::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool glucose421_iterate(
	PyObject *obj,
	Glucose421::vec<Glucose421::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? Glucose421::mkLit(l, false) : Glucose421::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_glucose421_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);
	Glucose421::vec<Glucose421::Lit> cl;
	int max_var = -1;

	if (glucose421_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose421_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Glucose421)
}

//
//=============================================================================
static PyObject *py_glucose421_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);
	Glucose421::vec<Glucose421::Lit> a;
	int max_var = -1;

	if (glucose421_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose421_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Glucose421)
}

//
//=============================================================================
static PyObject *py_glucose421_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);
	Glucose421::vec<Glucose421::Lit> a;
	int max_var = -1;

	if (glucose421_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose421_declare_vars(s, max_var);

		Glucose421::lbool res = Glucose421::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != Glucose421::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(Glucose421::toInt(res)));

		Py_RETURN_NONE; // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(Glucose421)
}

//
//=============================================================================
static PyObject *py_glucose421_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);
	Glucose421::vec<Glucose421::Lit> a;
	int max_var = -1;

	if (glucose421_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose421_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		Glucose421::vec<Glucose421::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = Glucose421::var(p[i]) * (Glucose421::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(Glucose421)
}

//
//=============================================================================
static PyObject *py_glucose421_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			glucose421_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Glucose421)
}

//
//=============================================================================
static PyObject *py_glucose421_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			glucose421_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Glucose421)
}

//
//=============================================================================
static PyObject *py_glucose421_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_glucose421_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_setincr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->setIncrementalMode();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_set_rnd_seed(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	double dbl;

	if (!PyArg_ParseTuple(args, "Od", &s_obj, &dbl))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->random_seed = dbl;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_set_rnd_freq(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	double dbl;

	if (!PyArg_ParseTuple(args, "Od", &s_obj, &dbl))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->random_var_freq = dbl;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_set_rnd_pol(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int b;

	if (!PyArg_ParseTuple(args, "Op", &s_obj, &b))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->rnd_pol = (bool) b;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_set_rnd_init_act(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int b;

	if (!PyArg_ParseTuple(args, "Op", &s_obj, &b))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->rnd_init_act = (bool) b;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_set_rnd_first_descent(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int b;

	if (!PyArg_ParseTuple(args, "Op", &s_obj, &b))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	s->randomizeFirstDescent = (bool) b;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose421::Solver *s = (Glucose421::Solver *)PyCObject_AsVoidPtr(s_obj);

	s->certifiedOutput = PyFile_AsFile(p_obj);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	Glucose421::Solver *s = (Glucose421::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	s->certifiedOutput = fdopen(fd, "w+");
	if (s->certifiedOutput == 0) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(s->certifiedOutput);
	Py_INCREF(p_obj);
#endif

	s->certifiedUNSAT  = true;
	s->certifiedPyFile = (void *)p_obj;

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)s->certifiedOutput);
}

//
//=============================================================================
static PyObject *py_glucose421_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	Glucose421::vec<Glucose421::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = Glucose421::var((*c)[i]) * (Glucose421::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	Glucose421::vec<Glucose421::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		Glucose421::lbool True = Glucose421::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_glucose421_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Glucose421::Solver *s = (Glucose421::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_glucose421_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose421::Solver *s = (Glucose421::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (s->certifiedUNSAT == true)
		PyFile_DecUseCount((PyFileObject *)(s->certifiedPyFile));
#else
	Glucose421::Solver *s = (Glucose421::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (s->certifiedUNSAT == true)
		Py_DECREF((PyObject *)s->certifiedPyFile);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_glucose421_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Glucose421::Solver *s = (Glucose421::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	Glucose421::Solver *s = (Glucose421::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_GLUCOSE421

// API for Lingeling
//=============================================================================
#ifdef WITH_LINGELING
static PyObject *py_lingeling_new(PyObject *self, PyObject *args)
{
	LGL *s = lglinit();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	lglsetopt(s, "simplify", 0);

	return void_to_pyobj((void *)s);
}

//
//=============================================================================
static PyObject *py_lingeling_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	LGL *s = (LGL *)pyobj_to_void(s_obj);

	// clause iterator
	PyObject *i_obj = PyObject_GetIter(c_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Clause does not seem to be an iterable object.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		lgladd(s, l);
		lglfreeze(s, abs(l));
	}

	lgladd(s, 0);
	Py_DECREF(i_obj);

	PyObject *ret = PyBool_FromLong((long)true);
	return ret;
}

//
//=============================================================================
static PyObject *py_lingeling_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	LGL *s = (LGL *)PyCObject_AsVoidPtr(s_obj);

	FILE *lgl_trace_fp = PyFile_AsFile(p_obj);

	lglsetrace(s, lgl_trace_fp);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	LGL *s = (LGL *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	FILE *lgl_trace_fp = fdopen(fd, "w+");
	if (lgl_trace_fp == NULL) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(lgl_trace_fp);
	lglsetrace(s, lgl_trace_fp);
	Py_INCREF(p_obj);
#endif

	lglsetopt (s, "druplig", 1);
	lglsetopt (s, "drupligtrace", 2);

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)lgl_trace_fp);
}

//
//=============================================================================
static PyObject *py_lingeling_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	LGL *s = (LGL *)pyobj_to_void(s_obj);

	// assumptions iterator
	PyObject *i_obj = PyObject_GetIter(a_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		lglassume(s, l);
	}

	Py_DECREF(i_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	bool res = lglsat(s) == 10 ? true : false;

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PyObject *ret = PyBool_FromLong((long)res);
	return ret;
}

//
//=============================================================================
static PyObject *py_lingeling_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	LGL *s = (LGL *)pyobj_to_void(s_obj);

	// phases iterator
	PyObject *i_obj = PyObject_GetIter(p_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int lit = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (lit == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		lglsetphase(s, lit);
	}

	Py_DECREF(i_obj);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_lingeling_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	LGL *s = (LGL *)pyobj_to_void(s_obj);

	int size = (int)PyList_Size(a_obj);

	vector<int> c;
	for (int i = 0; i < size; ++i) {
		PyObject *l_obj = PyList_GetItem(a_obj, i);
		int l = pyint_to_cint(l_obj);

		if (lglfailed(s, l))
			c.push_back(l);
	}

	PyObject *core = PyList_New(c.size());
	for (size_t i = 0; i < c.size(); ++i) {
		PyObject *lit = pyint_from_cint(c[i]);
		PyList_SetItem(core, i, lit);
	}

	if (c.size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_lingeling_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	LGL *s = (LGL *)pyobj_to_void(s_obj);

	int maxvar = lglmaxvar(s);
	if (maxvar) {
		PyObject *model = PyList_New(maxvar);
		for (int i = 1; i <= maxvar; ++i) {
			int l = lglderef(s, i) > 0 ? i : -i;

			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_lingeling_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	LGL *s = (LGL *)pyobj_to_void(s_obj);

	int nof_vars = lglmaxvar(s);

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_lingeling_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	LGL *s = (LGL *)pyobj_to_void(s_obj);

	int nof_cls = lglnclauses(s);

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_lingeling_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	LGL *s = (LGL *)PyCObject_AsVoidPtr(s_obj);

	if (p_obj != Py_None)
		PyFile_DecUseCount((PyFileObject *)p_obj);
#else
	LGL *s = (LGL *)PyCapsule_GetPointer(s_obj, NULL);

	if (p_obj != Py_None)
		Py_DECREF(p_obj);
#endif

	lglrelease(s);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_lingeling_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	LGL *s = (LGL *)pyobj_to_void(s_obj);

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)lglgetrests(s),
		"conflicts", (Py_ssize_t)lglgetconfs(s),
		"decisions", (Py_ssize_t)lglgetdecs(s),
		"propagations", (Py_ssize_t)lglgetprops(s)
	);
}
#endif  // WITH_LINGELING

// API for MapleChrono
//=============================================================================
#ifdef WITH_MAPLECHRONO
static PyObject *py_maplechrono_new(PyObject *self, PyObject *args)
{
	MapleChrono::Solver *s = new MapleChrono::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void maplechrono_declare_vars(
	MapleChrono::Solver *s,
	const int max_id
)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool maplechrono_iterate(
	PyObject *obj,
	MapleChrono::vec<MapleChrono::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? MapleChrono::mkLit(l, false) : MapleChrono::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_maplechrono_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);
	MapleChrono::vec<MapleChrono::Lit> cl;
	int max_var = -1;

	if (maplechrono_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplechrono_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MapleChrono)
}

//
//=============================================================================
static PyObject *py_maplechrono_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);
	MapleChrono::vec<MapleChrono::Lit> a;
	int max_var = -1;

	if (maplechrono_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplechrono_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MapleChrono)
}

//
//=============================================================================
static PyObject *py_maplechrono_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);
	MapleChrono::vec<MapleChrono::Lit> a;
	int max_var = -1;

	if (maplechrono_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplechrono_declare_vars(s, max_var);

		MapleChrono::lbool res = MapleChrono::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != MapleChrono::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(MapleChrono::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(MapleChrono)
}

//
//=============================================================================
static PyObject *py_maplechrono_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);
	MapleChrono::vec<MapleChrono::Lit> a;
	int max_var = -1;

	if (maplechrono_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplechrono_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		MapleChrono::vec<MapleChrono::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = MapleChrono::var(p[i]) * (MapleChrono::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(MapleChrono)
}

//
//=============================================================================
static PyObject *py_maplechrono_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplechrono_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(MapleChrono)
}

//
//=============================================================================
static PyObject *py_maplechrono_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplechrono_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplechrono_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplechrono_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplechrono_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MapleChrono::Solver *s = (MapleChrono::Solver *)PyCObject_AsVoidPtr(s_obj);

	s->drup_file = PyFile_AsFile(p_obj);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	MapleChrono::Solver *s = (MapleChrono::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	s->drup_file = fdopen(fd, "w+");
	if (s->drup_file == 0) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(s->drup_file);
	Py_INCREF(p_obj);
#endif

	s->drup_pyfile = (void *)p_obj;

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)s->drup_file);
}

//
//=============================================================================
static PyObject *py_maplechrono_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);

	MapleChrono::vec<MapleChrono::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = MapleChrono::var((*c)[i]) * (MapleChrono::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplechrono_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	MapleChrono::vec<MapleChrono::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		MapleChrono::lbool True = MapleChrono::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplechrono_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_maplechrono_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleChrono::Solver *s = (MapleChrono::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_maplechrono_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MapleChrono::Solver *s = (MapleChrono::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (s->drup_file)
		PyFile_DecUseCount((PyFileObject *)(s->drup_pyfile));
#else
	MapleChrono::Solver *s = (MapleChrono::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (s->drup_file)
		Py_DECREF((PyObject *)s->drup_pyfile);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplechrono_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MapleChrono::Solver *s = (MapleChrono::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	MapleChrono::Solver *s = (MapleChrono::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_MAPLECHRONO

// API for Maplesat
//=============================================================================
#ifdef WITH_MAPLESAT
static PyObject *py_maplesat_new(PyObject *self, PyObject *args)
{
	Maplesat::Solver *s = new Maplesat::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void maplesat_declare_vars(
	Maplesat::Solver *s,
	const int max_id
)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool maplesat_iterate(
	PyObject *obj,
	Maplesat::vec<Maplesat::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? Maplesat::mkLit(l, false) : Maplesat::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_maplesat_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplesat_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);
	Maplesat::vec<Maplesat::Lit> cl;
	int max_var = -1;

	if (maplesat_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplesat_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Maplesat)
}

//
//=============================================================================
static PyObject *py_maplesat_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);
	Maplesat::vec<Maplesat::Lit> a;
	int max_var = -1;

	if (maplesat_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplesat_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Maplesat)
}

//
//=============================================================================
static PyObject *py_maplesat_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);
	Maplesat::vec<Maplesat::Lit> a;
	int max_var = -1;

	if (maplesat_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplesat_declare_vars(s, max_var);

		Maplesat::lbool res = Maplesat::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != Maplesat::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(Maplesat::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(Maplesat)
}

//
//=============================================================================
static PyObject *py_maplesat_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);
	Maplesat::vec<Maplesat::Lit> a;
	int max_var = -1;

	if (maplesat_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplesat_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		Maplesat::vec<Maplesat::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = Maplesat::var(p[i]) * (Maplesat::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(Maplesat)
}

//
//=============================================================================
static PyObject *py_maplesat_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplesat_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Maplesat)
}

//
//=============================================================================
static PyObject *py_maplesat_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplesat_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplesat_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplesat_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplesat_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Maplesat::Solver *s = (Maplesat::Solver *)PyCObject_AsVoidPtr(s_obj);

	s->drup_file = PyFile_AsFile(p_obj);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	Maplesat::Solver *s = (Maplesat::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	s->drup_file = fdopen(fd, "w+");
	if (s->drup_file == 0) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(s->drup_file);
	Py_INCREF(p_obj);
#endif

	s->drup_pyfile = (void *)p_obj;

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)s->drup_file);
}

//
//=============================================================================
static PyObject *py_maplesat_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	Maplesat::vec<Maplesat::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = Maplesat::var((*c)[i]) * (Maplesat::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplesat_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	Maplesat::vec<Maplesat::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		Maplesat::lbool True = Maplesat::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplesat_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_maplesat_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Maplesat::Solver *s = (Maplesat::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_maplesat_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Maplesat::Solver *s = (Maplesat::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (s->drup_file)
		PyFile_DecUseCount((PyFileObject *)(s->drup_pyfile));
#else
	Maplesat::Solver *s = (Maplesat::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (s->drup_file)
		Py_DECREF((PyObject *)s->drup_pyfile);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplesat_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Maplesat::Solver *s = (Maplesat::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	Maplesat::Solver *s = (Maplesat::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_MAPLESAT

// API for MapleCM
//=============================================================================
#ifdef WITH_MAPLECM
static PyObject *py_maplecm_new(PyObject *self, PyObject *args)
{
	MapleCM::Solver *s = new MapleCM::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void maplecm_declare_vars(
	MapleCM::Solver *s,
	const int max_id
)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool maplecm_iterate(
	PyObject *obj,
	MapleCM::vec<MapleCM::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? MapleCM::mkLit(l, false) : MapleCM::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_maplecm_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplecm_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);
	MapleCM::vec<MapleCM::Lit> cl;
	int max_var = -1;

	if (maplecm_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplecm_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MapleCM)
}

//
//=============================================================================
static PyObject *py_maplecm_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);
	MapleCM::vec<MapleCM::Lit> a;
	int max_var = -1;

	if (maplecm_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplecm_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MapleCM)
}

//
//=============================================================================
static PyObject *py_maplecm_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);
	MapleCM::vec<MapleCM::Lit> a;
	int max_var = -1;

	if (maplecm_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplecm_declare_vars(s, max_var);

		MapleCM::lbool res = MapleCM::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != MapleCM::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(MapleCM::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(MapleCM)
}

//
//=============================================================================
static PyObject *py_maplecm_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);
	MapleCM::vec<MapleCM::Lit> a;
	int max_var = -1;

	if (maplecm_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplecm_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		MapleCM::vec<MapleCM::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = MapleCM::var(p[i]) * (MapleCM::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(MapleCM)
}

//
//=============================================================================
static PyObject *py_maplecm_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			maplecm_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(MapleCM)
}

//
//=============================================================================
static PyObject *py_maplecm_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplecm_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplecm_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplecm_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplecm_tracepr(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MapleCM::Solver *s = (MapleCM::Solver *)PyCObject_AsVoidPtr(s_obj);

	s->drup_file = PyFile_AsFile(p_obj);
	PyFile_IncUseCount((PyFileObject *)p_obj);
#else
	MapleCM::Solver *s = (MapleCM::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	int fd = PyObject_AsFileDescriptor(p_obj);
	if (fd == -1) {
		PyErr_SetString(SATError, "Cannot create proof file descriptor!");
		return NULL;
	}

	s->drup_file = fdopen(fd, "w+");
	if (s->drup_file == 0) {
		PyErr_SetString(SATError, "Cannot create proof file pointer!");
		return NULL;
	}

	setlinebuf(s->drup_file);
	Py_INCREF(p_obj);
#endif

	s->drup_pyfile = (void *)p_obj;

	// handing the stream back so that get_proof() can flush it
	return void_to_pyobj((void *)s->drup_file);
}

//
//=============================================================================
static PyObject *py_maplecm_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	MapleCM::vec<MapleCM::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = MapleCM::var((*c)[i]) * (MapleCM::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplecm_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	MapleCM::vec<MapleCM::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		MapleCM::lbool True = MapleCM::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplecm_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_maplecm_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MapleCM::Solver *s = (MapleCM::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_maplecm_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MapleCM::Solver *s = (MapleCM::Solver *)PyCObject_AsVoidPtr(s_obj);

	if (s->drup_file)
		PyFile_DecUseCount((PyFileObject *)(s->drup_pyfile));
#else
	MapleCM::Solver *s = (MapleCM::Solver *)PyCapsule_GetPointer(s_obj, NULL);

	if (s->drup_file)
		Py_DECREF((PyObject *)s->drup_pyfile);
#endif

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_maplecm_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MapleCM::Solver *s = (MapleCM::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	MapleCM::Solver *s = (MapleCM::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_MAPLECM

// API for MergeSat 3
//=============================================================================
#ifdef WITH_MERGESAT3
static PyObject *py_mergesat3_new(PyObject *self, PyObject *args)
{
	MergeSat3::Solver *s = new MergeSat3::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void mergesat3_declare_vars(MergeSat3::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool mergesat3_iterate(
	PyObject *obj,
	MergeSat3::vec<MergeSat3::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? MergeSat3::mkLit(l, false) : MergeSat3::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_mergesat3_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);
	MergeSat3::vec<MergeSat3::Lit> cl;
	int max_var = -1;

	if (mergesat3_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			mergesat3_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MergeSat3)
}

//
//=============================================================================
static PyObject *py_mergesat3_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);
	MergeSat3::vec<MergeSat3::Lit> a;
	int max_var = -1;

	if (mergesat3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			mergesat3_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MergeSat3)
}

//
//=============================================================================
static PyObject *py_mergesat3_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);
	MergeSat3::vec<MergeSat3::Lit> a;
	int max_var = -1;

	if (mergesat3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			mergesat3_declare_vars(s, max_var);

		MergeSat3::lbool res = MergeSat3::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != MergeSat3::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(MergeSat3::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(MergeSat3)
}

//
//=============================================================================
static PyObject *py_mergesat3_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);
	MergeSat3::vec<MergeSat3::Lit> a;
	int max_var = -1;

	if (mergesat3_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			mergesat3_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		MergeSat3::vec<MergeSat3::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = MergeSat3::var(p[i]) * (MergeSat3::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(MergeSat3)
}

//
//=============================================================================
static PyObject *py_mergesat3_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			mergesat3_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(MergeSat3)
}

//
//=============================================================================
static PyObject *py_mergesat3_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_mergesat3_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_mergesat3_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_mergesat3_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_mergesat3_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	MergeSat3::vec<MergeSat3::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = MergeSat3::var((*c)[i]) * (MergeSat3::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_mergesat3_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	MergeSat3::vec<MergeSat3::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		MergeSat3::lbool True = MergeSat3::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_mergesat3_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_mergesat3_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_mergesat3_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MergeSat3::Solver *s = (MergeSat3::Solver *)pyobj_to_void(s_obj);

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_mergesat3_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MergeSat3::Solver *s = (MergeSat3::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	MergeSat3::Solver *s = (MergeSat3::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_MERGESAT3

// API for Minicard
//=============================================================================
#ifdef WITH_MINICARD
static PyObject *py_minicard_new(PyObject *self, PyObject *args)
{
	Minicard::Solver *s = new Minicard::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void minicard_declare_vars(Minicard::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool minicard_iterate(
	PyObject *obj,
	Minicard::vec<Minicard::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? Minicard::mkLit(l, false) : Minicard::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_minicard_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minicard_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);
	Minicard::vec<Minicard::Lit> cl;
	int max_var = -1;

	if (minicard_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minicard_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Minicard)
}

//
//=============================================================================
static PyObject *py_minicard_add_am(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;
	int64_t rhs;

	if (!PyArg_ParseTuple(args, "OOl", &s_obj, &c_obj, &rhs))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);
	Minicard::vec<Minicard::Lit> cl;
	int max_var = -1;

	if (minicard_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minicard_declare_vars(s, max_var);

		bool res = s->addAtMost(cl, rhs);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Minicard)
}

//
//=============================================================================
static PyObject *py_minicard_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);
	Minicard::vec<Minicard::Lit> a;
	int max_var = -1;

	if (minicard_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minicard_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Minicard)
}

//
//=============================================================================
static PyObject *py_minicard_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);
	Minicard::vec<Minicard::Lit> a;
	int max_var = -1;

	if (minicard_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minicard_declare_vars(s, max_var);

		Minicard::lbool res = Minicard::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != Minicard::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(Minicard::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(Minicard)
}

//
//=============================================================================
static PyObject *py_minicard_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);
	Minicard::vec<Minicard::Lit> a;
	int max_var = -1;

	if (minicard_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minicard_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		Minicard::vec<Minicard::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = Minicard::var(p[i]) * (Minicard::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(Minicard)
}

//
//=============================================================================
static PyObject *py_minicard_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minicard_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Minicard)
}

//
//=============================================================================
static PyObject *py_minicard_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			minicard_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Minicard)
}

//
//=============================================================================
static PyObject *py_minicard_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_minicard_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minicard_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minicard_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minicard_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minicard_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	Minicard::vec<Minicard::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = Minicard::var((*c)[i]) * (Minicard::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minicard_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	Minicard::vec<Minicard::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		Minicard::lbool True = Minicard::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minicard_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_minicard_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_minicard_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minicard::Solver *s = (Minicard::Solver *)pyobj_to_void(s_obj);

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minicard_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Minicard::Solver *s = (Minicard::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	Minicard::Solver *s = (Minicard::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_MINICARD

// API for MiniSat 2.2
//=============================================================================
#ifdef WITH_MINISAT22
static PyObject *py_minisat22_new(PyObject *self, PyObject *args)
{
	Minisat22::Solver *s = new Minisat22::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void minisat22_declare_vars(Minisat22::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool minisat22_iterate(
	PyObject *obj,
	Minisat22::vec<Minisat22::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? Minisat22::mkLit(l, false) : Minisat22::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_minisat22_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisat22_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);
	Minisat22::vec<Minisat22::Lit> cl;
	int max_var = -1;

	if (minisat22_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisat22_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Minisat22)
}

//
//=============================================================================
static PyObject *py_minisat22_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);
	Minisat22::vec<Minisat22::Lit> a;
	int max_var = -1;

	if (minisat22_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisat22_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(Minisat22)
}

//
//=============================================================================
static PyObject *py_minisat22_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);
	Minisat22::vec<Minisat22::Lit> a;
	int max_var = -1;

	if (minisat22_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisat22_declare_vars(s, max_var);

		Minisat22::lbool res = Minisat22::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != Minisat22::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(Minisat22::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(Minisat22)
}

//
//=============================================================================
static PyObject *py_minisat22_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);
	Minisat22::vec<Minisat22::Lit> a;
	int max_var = -1;

	if (minisat22_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisat22_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		Minisat22::vec<Minisat22::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = Minisat22::var(p[i]) * (Minisat22::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(Minisat22)
}

//
//=============================================================================
static PyObject *py_minisat22_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisat22_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), p[i] < 0);

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Minisat22)
}

//
//=============================================================================
static PyObject *py_minisat22_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			minisat22_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(Minisat22)
}

//
//=============================================================================
static PyObject *py_minisat22_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_minisat22_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisat22_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisat22_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisat22_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisat22_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	Minisat22::vec<Minisat22::Lit> *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = Minisat22::var((*c)[i]) * (Minisat22::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisat22_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	Minisat22::vec<Minisat22::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		Minisat22::lbool True = Minisat22::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisat22_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_minisat22_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_minisat22_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	Minisat22::Solver *s = (Minisat22::Solver *)pyobj_to_void(s_obj);

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisat22_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	Minisat22::Solver *s = (Minisat22::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	Minisat22::Solver *s = (Minisat22::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_MINISAT22

// API for MiniSat from github
//=============================================================================
#ifdef WITH_MINISATGH
static PyObject *py_minisatgh_new(PyObject *self, PyObject *args)
{
	MinisatGH::Solver *s = new MinisatGH::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void minisatgh_declare_vars(MinisatGH::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool minisatgh_iterate(
	PyObject *obj,
	MinisatGH::vec<MinisatGH::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? MinisatGH::mkLit(l, false) : MinisatGH::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static PyObject *py_minisatgh_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatgh_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);
	MinisatGH::vec<MinisatGH::Lit> cl;
	int max_var = -1;

	if (minisatgh_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatgh_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MinisatGH)
}

//
//=============================================================================
static PyObject *py_minisatgh_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);
	MinisatGH::vec<MinisatGH::Lit> a;
	int max_var = -1;

	if (minisatgh_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatgh_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MinisatGH)
}

//
//=============================================================================
static PyObject *py_minisatgh_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);
	MinisatGH::vec<MinisatGH::Lit> a;
	int max_var = -1;

	if (minisatgh_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatgh_declare_vars(s, max_var);

		MinisatGH::lbool res = MinisatGH::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (res != MinisatGH::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(MinisatGH::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(MinisatGH)
}

//
//=============================================================================
static PyObject *py_minisatgh_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);
	MinisatGH::vec<MinisatGH::Lit> a;
	int max_var = -1;

	if (minisatgh_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatgh_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		MinisatGH::vec<MinisatGH::Lit> p;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = MinisatGH::var(p[i]) * (MinisatGH::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(MinisatGH)
}

//
//=============================================================================
static PyObject *py_minisatgh_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatgh_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), MinisatGH::lbool(p[i] < 0));

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(MinisatGH)
}

//
//=============================================================================
static PyObject *py_minisatgh_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			minisatgh_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(MinisatGH)
}

//
//=============================================================================
static PyObject *py_minisatgh_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_minisatgh_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatgh_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatgh_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatgh_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatgh_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	MinisatGH::LSet *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = MinisatGH::var((*c)[i]) * (MinisatGH::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatgh_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	MinisatGH::vec<MinisatGH::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		MinisatGH::lbool True = MinisatGH::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatgh_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_minisatgh_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_minisatgh_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatGH::Solver *s = (MinisatGH::Solver *)pyobj_to_void(s_obj);

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatgh_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MinisatGH::Solver *s = (MinisatGH::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	MinisatGH::Solver *s = (MinisatGH::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}
#endif  // WITH_MINISATGH

// API for MiniSat with External Propagation
//=============================================================================
#ifdef WITH_MINISATEP
static PyObject *py_minisatep_new(PyObject *self, PyObject *args)
{
	MinisatEP::Solver *s = new MinisatEP::Solver();

	if (s == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)s);
}

// auxiliary function for declaring new variables
//=============================================================================
static inline void minisatep_declare_vars(MinisatEP::Solver *s, const int max_id)
{
	while (s->nVars() < max_id + 1)
		s->newVar();
}

// translating an iterable to vec<Lit>
//=============================================================================
static inline bool minisatep_iterate(
	PyObject *obj,
	MinisatEP::vec<MinisatEP::Lit>& v,
	int& max_var
)
{
	// iterator object
	PyObject *i_obj = PyObject_GetIter(obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Object does not seem to be an iterable.");
		return false;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return false;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return false;
		}

		v.push((l > 0) ? MinisatEP::mkLit(l, false) : MinisatEP::mkLit(-l, true));

		if (abs(l) > max_var)
			max_var = abs(l);
	}

	Py_DECREF(i_obj);
	return true;
}

//
//=============================================================================
static thread_local bool pyminisatep_callback_failed = false;

class PyExternalPropagatorEP : public MinisatEP::ExternalPropagator {
private:
	PyObject *py_prop;
	// cached methods of the propagator (NULL if missing)
	PyObject *m_assign, *m_level, *m_backtrack, *m_check, *m_decide;
	PyObject *m_propagate, *m_reason, *m_add, *m_has;
	std::vector<int> provide_reason_queue;
	std::vector<int> add_clause_queue;
	std::vector<int> propagations_queue;
	std::vector<PyObject*> reason_clauses; // if propagate_gives_reason = true
	std::vector<PyObject*> ext_clauses; // if multi_clause = true
public:
	bool passive;
	bool enable;
	bool disable;
	int zero_level;
	bool combined_has_clause;
	bool multi_clause;
	bool propagate_gives_reason;
	PyExternalPropagatorEP (PyObject *py_propagator) {
		if (PyErr_Occurred()) {
			PyErr_Print();
		}
		py_prop = py_propagator;
		passive = enable = disable = false;
		zero_level = true;
		combined_has_clause = true;
		multi_clause = false;
		propagate_gives_reason = false;
		pyminisatep_callback_failed = false;
		pyprop_cache();
	}

	// get a method of the python propagator; NULL if it is missing
	PyObject *pyprop_method(const char *name) {
		PyObject *meth = PyObject_GetAttrString(py_prop, name);
		if (meth == NULL)
			PyErr_Clear();
		return meth;
	}
	// cache all the methods, so that they are not looked up by name in
	// every single callback (which is expensive)
	void pyprop_cache() {
		m_assign    = pyprop_method("on_assignment");
		m_level     = pyprop_method("on_new_level");
		m_backtrack = pyprop_method("on_backtrack");
		m_check     = pyprop_method("check_model");
		m_decide    = pyprop_method("decide");
		m_propagate = pyprop_method("propagate");
		m_reason    = pyprop_method("provide_reason");
		m_add       = pyprop_method("add_clause");
		m_has       = pyprop_method("has_clause");
	}
	// release the cached methods
	void pyprop_uncache() {
		Py_CLEAR(m_assign); Py_CLEAR(m_level); Py_CLEAR(m_backtrack);
		Py_CLEAR(m_check); Py_CLEAR(m_decide); Py_CLEAR(m_propagate);
		Py_CLEAR(m_reason); Py_CLEAR(m_add); Py_CLEAR(m_has);
	}
	// call a cached method with up to two arguments; if the method is
	// missing, it is called by name, which reports the error as before
	PyObject *pyprop_call(PyObject *meth, const char *name,
			PyObject *arg1 = NULL, PyObject *arg2 = NULL) {
		if (meth != NULL)
			return PyObject_CallFunctionObjArgs(meth, arg1, arg2, NULL);

		PyObject *pyname = PyUnicode_FromString(name);
		if (pyname == NULL)
			return NULL;
		PyObject *res = PyObject_CallMethodObjArgs(py_prop, pyname, arg1, arg2, NULL);
		Py_DECREF(pyname);
		return res;
	}
	// call a cached method with integer arguments
	PyObject *pyprop_call_int(PyObject *meth, const char *name, int a1) {
		PyObject *arg1 = PyLong_FromLong(a1);
		if (arg1 == NULL)
			return NULL;
		PyObject *res = pyprop_call(meth, name, arg1);
		Py_DECREF(arg1);
		return res;
	}
	PyObject *pyprop_call_int(PyObject *meth, const char *name, int a1, int a2) {
		PyObject *arg1 = PyLong_FromLong(a1), *arg2 = PyLong_FromLong(a2);
		if (arg1 == NULL || arg2 == NULL) {
			Py_XDECREF(arg1); Py_XDECREF(arg2);
			return NULL;
		}
		PyObject *res = pyprop_call(meth, name, arg1, arg2);
		Py_DECREF(arg1); Py_DECREF(arg2);
		return res;
	}

	// dereference the python propagator
	bool pyprop_delete() {
		if (py_prop == NULL) {
			return false;
		}
		pyprop_uncache();
		Py_DECREF(py_prop);
		py_prop = NULL;
		return true;
	}
	// check if a python propagator is attached
	bool pyprop_has() {
		if (py_prop == NULL) {
			return false;
		}
		return true;
	}
	// attach a python propagator (for use if we later want to implement something that
	// allows us to detach and reattach propagators on the fly)
	bool pyprop_reattach(PyObject *py_propagator) {
		if (py_prop == NULL) {
			pyprop_delete();
		}
		pyprop_uncache();
		py_prop = py_propagator;
		pyprop_cache();
		return true; // TODO add error checking
	}
	// Notify the propagator about assignments to observed variables.
	// The notification is not necessarily eager. It usually happens before
	// the call of propagator callbacks and when a driving clause is leading
	// to an assignment.
	//
	void notify_assignment (const std::vector<int> &lits) {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return;
		}

		if (!zero_level && passive)
			return;

		for (size_t i = 0; i < lits.size(); ++i) {
			int lit = lits[i];
			int is_fixed = zero_level ? 1 : 0;

			PyObject *status = pyprop_call_int(m_assign, "on_assignment", lit, is_fixed);
			if (status == NULL) {
				pyminisatep_callback_failed = true;
				return;
			}
			Py_DECREF(status);
		}
	}
	void notify_new_decision_level () {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return;
		}

		if (enable && zero_level) {
			/* enabling at level 0 only! */
			passive = false;
			enable  = false;
		}

		zero_level = false;

		if (passive)
			return;

		PyObject *status = pyprop_call(m_level, "on_new_level");
		if (status == NULL) {
			pyminisatep_callback_failed = true;
			return;
		}
		Py_DECREF(status);
	}
	void notify_backtrack (size_t new_level) {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return;
		}

		if (!passive) {
			propagations_queue.clear(); // we need to clear propagation
						    // queue when backtracking!

			PyObject *status = pyprop_call_int(m_backtrack, "on_backtrack", (int)new_level);
			if (status == NULL) {
				pyminisatep_callback_failed = true;
				return;
			}
			Py_DECREF(status);
		}

		zero_level = (new_level == 0);

		if (disable && zero_level) {
			/* disable at level 0 only! */
			passive = true;
			disable = false;
		}
	}

	// Check by the external propagator the found complete solution (after
	// solution reconstruction). If it returns false, the propagator must
	// provide an external clause during the next callback.
	//
	bool cb_check_found_model (const std::vector<int> &model) {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return true;
		}

		// convert to python list
		PyObject *pylist = vector_to_pylist(model);

		if (pylist == NULL) {
			PyErr_SetString(PyExc_RuntimeError, "Could not convert from vector to python list.");
			return false;
		}
		PyObject *status = pyprop_call(m_check, "check_model", pylist);
		if (status == NULL) {
			Py_DECREF(pylist);
			pyminisatep_callback_failed = true;
			return true;
		}
		int res = PyObject_IsTrue(status);
		if (res == -1) {
			Py_DECREF(pylist);
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Error converting check_model return to C boolean");
			return false;
		}
		Py_DECREF(pylist);
		Py_DECREF(status);
		return res;
	}

	// Ask the external propagator for the next decision literal. If it
	// returns 0, the solver makes its own choice.
	//
	int cb_decide () {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return 0;
		}

		if (passive)
			return 0;

		PyObject *status = pyprop_call(m_decide, "decide");
		if (status == NULL) {
			pyminisatep_callback_failed = true;
			return 0;
		}
		int result = pyint_to_cint(status);

		if (PyErr_Occurred() != NULL) {
			Py_DECREF(status);
			pyminisatep_callback_failed = true;
			return 0;
		}
		Py_DECREF(status);
		return result;
	}

	// Ask the external propagator if there is an external propagation to make
	// under the current assignment. It returns either a literal to be
	// propagated or 0, indicating that there is no external propagation under
	// the current assignment.
	//
	int cb_propagate () {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return 0;
		}

		if (!zero_level && passive)
			return 0;

		int res = 0;
		// if propagate gives reason, we use reason_clauses queue
		if (propagate_gives_reason) {
			// if queue is empty
			if (reason_clauses.empty()) {
				// call python method
				PyObject *status = pyprop_call(m_propagate, "propagate");
				if (status == NULL) {
					pyminisatep_callback_failed = true;
					return 0;
				}

				// put into queue
				//check if the list is empty
				if (PyList_Check(status)) {
					if (PyList_GET_SIZE(status) > 0) {
						bool succ = pyiter_to_pyitervector(status, reason_clauses);
						if (!succ) {
							PyErr_SetString(PyExc_RuntimeError, "Could not convert return value of 'propagate' to vector.");
							Py_DECREF(status);
							pyminisatep_callback_failed = true;
							return 0;
						}
						reverse(reason_clauses.begin(), reason_clauses.end());
					}
				} else {
					Py_DECREF(status);
					PyErr_SetString(PyExc_TypeError, "Python method 'provide reason' did not give a list return value.");
					pyminisatep_callback_failed = true;
					return 0;
				}
				Py_DECREF(status);
			}
			if (!reason_clauses.empty()) {
				// get item from queue
				PyObject *sel = *reason_clauses.rbegin();
				// pop item
				reason_clauses.pop_back();
				// get first literal and put all values into add_reason_queue
				provide_reason_queue.clear();
				if (!PyList_Check(sel)) {
					PyErr_SetString(PyExc_TypeError, "'propagate' gave something that isn't a pylist.");
					Py_DECREF(sel);
					pyminisatep_callback_failed = true;
					return 0;
				}
				int plist_size = PyList_GET_SIZE(sel);
				if (plist_size < 1) {
					PyErr_SetString(PyExc_ValueError, "Propagate gave an empty reason clause.");
					Py_DECREF(sel);
					pyminisatep_callback_failed = true;
					return 0;
				}
				PyObject *plit = PyList_GET_ITEM(sel, 0); // get first item
				if (!pyint_check(plit)) {
					PyErr_SetString(PyExc_ValueError, "Propagate has a non-integer in its clauses.");
					Py_DECREF(sel);
					pyminisatep_callback_failed = true;
					return 0;
				}
				res = pyint_to_cint(plit);
				provide_reason_queue.reserve(plist_size);
				for (int i = plist_size-1; i > 0; i--) {
					plit = PyList_GET_ITEM(sel, i); // get item
					if (!pyint_check(plit)) {
						PyErr_SetString(PyExc_ValueError, "Propagate has a non-integer in its clauses.");
						Py_DECREF(sel);
						pyminisatep_callback_failed = true;
						return 0;
					}
					provide_reason_queue.push_back(pyint_to_cint(plit)); // push
				}
				provide_reason_queue.push_back(res);
			}

			return res;
		}
		// if queue is empty
		if (propagations_queue.empty()) {
			// call python method
			PyObject *status = pyprop_call(m_propagate, "propagate");
			if (status == NULL) {
				pyminisatep_callback_failed = true;
				return 0;
			}
			if (propagate_gives_reason) { // get propagate to give: [[reason_clauses]] where first literal in clause is propagated

			}
			// put into queue
			int dummy_max = 0;
			//check if the list is empty
			if (PyList_Check(status)) {
				if (PyList_GET_SIZE(status) > 0) {
					pyiter_to_vector(status, propagations_queue, dummy_max);
					reverse(propagations_queue.begin(), propagations_queue.end());
				}
			} else {
				Py_DECREF(status);
				PyErr_SetString(PyExc_TypeError, "Python method 'propagate' did not give a list return value.");
				pyminisatep_callback_failed = true;
				return 0;
			}
			Py_DECREF(status);
		}
		if (!propagations_queue.empty()) {
			// get item from queue
			res = *propagations_queue.rbegin();
			// pop item
			propagations_queue.pop_back();
			// ensure we end with a 0
			if (propagations_queue.empty() && res != 0) {
				propagations_queue.push_back(0);
			}
		}

		return res;
	}

	// Ask the external propagator for the reason clause of a previous
	// external propagation step (done by cb_propagate). The clause must be
	// added literal-by-literal closed with a 0. Further, the clause must
	// contain the propagated literal.
	//
	int cb_add_reason_clause_lit (int propagated_lit) {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return 0;
		}

		if (!zero_level && passive)
			return 0;

		int res = 0;
		// if queue is empty
		if (provide_reason_queue.empty()) {
			if (propagate_gives_reason) {
				// error?
				PyErr_SetString(PyExc_RuntimeError, "provide reason queue is empty, but it shouldn't be?");
				pyminisatep_callback_failed = true;
				return 0;
			}
			// call python method
			PyObject *status = pyprop_call_int(m_reason, "provide_reason", propagated_lit);
			if (status == NULL) {
				pyminisatep_callback_failed = true;
				return 0;
			}
			// put into queue
			int dummy_max = 0;
			//check if the list is empty
			if (PyList_Check(status)) {
				if (PyList_GET_SIZE(status) > 0) {
					pyiter_to_vector(status, provide_reason_queue, dummy_max);
				}
			} else {
				Py_DECREF(status);
				PyErr_SetString(PyExc_TypeError, "Python method 'provide reason' did not give a list return value.");
				pyminisatep_callback_failed = true;
				return 0;
			}
			Py_DECREF(status);
		}
		if (!provide_reason_queue.empty()) {
			// get item from queue
			res = *provide_reason_queue.rbegin();
			// pop item
			provide_reason_queue.pop_back();
			// ensure we end with a 0
			if (provide_reason_queue.empty() && res != 0) {
				provide_reason_queue.push_back(0);
			}
		}

		return res;
	}

	// The following two functions are used to add external clauses to the
	// solver during the CDCL loop. The external clause is added
	// literal-by-literal and learned by the solver as an irredundant
	// (original) input clause. The clause can be arbitrary, but if it is
	// root-satisfied or tautology, the solver will ignore it without learning
	// it. Root-falsified literals are eagerly removed from the clause.
	// Falsified clauses trigger conflict analysis, propagating clauses
	// trigger propagation. In case chrono is 0, the solver backtracks to
	// propagate the new literal on the right decision level, otherwise it
	// potentially will be an out-of-order assignment on the current level.
	// Unit clauses always (unless root-satisfied, see above) trigger
	// backtracking (independently from the value of the chrono option and
	// independently from being falsified or satisfied or unassigned) to level
	// 0. Empty clause (or root falsified clause, see above) makes the problem
	// unsat and stops the search immediately. A literal 0 must close the
	// clause.
	//
	// The external propagator indicates that there is a clause to add.
	//
	// TODO check if this works and polish it up
	bool py_callmethod_to_vec (const char *name,std::vector<int>& outvect_int, std::vector<PyObject*>& outvect_pyobj) {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return false;
		}

		PyObject *status = pyprop_call(m_add, "add_clause");
		if (status == NULL) {
			pyminisatep_callback_failed = true;
			return false;
		}
		// put into queue
		int dummy_max = 0;
		bool succ;
		if (!multi_clause) { //fill in add_clause_queue
			succ = pyiter_to_vector(status, outvect_int, dummy_max); // is a list of literals
		} else { // fill in ext_clauses
			succ = pyiter_to_pyitervector(status, outvect_pyobj); // is a list of clauses
		}
		if (!succ) {
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
			pyminisatep_callback_failed = true;
			return false;
		}
		Py_DECREF(status);
		if (multi_clause) {
			if (outvect_pyobj.empty()) {
				return true;
			}
			// put a clause from outvect_pyobj into outvect_int if not empty
			PyObject *sel = *outvect_pyobj.rbegin();
			outvect_pyobj.pop_back();
			if (!pyiter_to_vector(sel, outvect_int, dummy_max)) {
				Py_DECREF(sel);
				PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
				pyminisatep_callback_failed = true;
				return false;
			}
			Py_DECREF(sel);
		}
		return true;
	}
	bool cb_has_external_clause (bool &is_forgettable) {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return false;
		}

		is_forgettable = false;

		if (combined_has_clause) {
			if (!(add_clause_queue.empty())) {
				perror("Warning: calling has_external clause while clauses are still in queue");
				add_clause_queue.clear();
			}
			if ((!(ext_clauses.empty())) && multi_clause) { // add_clause_queue should be empty
									// put item from ext_clauses into add_clause_queue
				int dummy_max = 0;
				// put a clause from outvect_pyobj into outvect_int
				PyObject *sel = *ext_clauses.rbegin();
				ext_clauses.pop_back();
				if (!pyiter_to_vector(sel, add_clause_queue, dummy_max)) {
					Py_DECREF(sel);
					PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
					return false;
				}
				Py_DECREF(sel);
				// return
				return !(add_clause_queue.empty());
			}
			// query has_clause
			if (!py_callmethod_to_vec("add_clause",add_clause_queue,ext_clauses)) {
				return false;
			}
			// if no clause, return false
			// if has clause, return true
			return !(add_clause_queue.empty());
		}
		PyObject *status = pyprop_call(m_has, "has_clause");
		if (status == NULL) {
			pyminisatep_callback_failed = true;
			return false;
		}
		int res = PyObject_IsTrue(status);
		if (res == -1) {
			Py_DECREF(status);
			PyErr_SetString(PyExc_RuntimeError, "Error converting has_clause return to C boolean");
			pyminisatep_callback_failed = true;
			return false;
		}
		Py_DECREF(status);
		return res;
	}

	// The actual function called to add the external clause.
	//
	int cb_add_external_clause_lit () {
		if (PyErr_Occurred()) {
			pyminisatep_callback_failed = true;
			return 0;
		}

		if (combined_has_clause) {
			int val;
			// if queue empty, return 0
			if (add_clause_queue.empty()) {
				return 0;
			}
			// else pop from queue
			val = *add_clause_queue.rbegin();
			add_clause_queue.pop_back();
			return val;
		}
		int res = 0;
		// if queue is empty
		if ((!(ext_clauses.empty())) && multi_clause && (add_clause_queue.empty())) { // first check if we have a clause queued up
											      // put item from ext_clauses into add_clause_queue
			int dummy_max = 0;
			// put a clause from outvect_pyobj into outvect_int
			PyObject *sel = *ext_clauses.rbegin();
			ext_clauses.pop_back();
			if (!pyiter_to_vector(sel, add_clause_queue, dummy_max)) {
				Py_DECREF(sel);
				PyErr_SetString(PyExc_RuntimeError, "Could not convert python iterable to vector.");
				pyminisatep_callback_failed = true;
				return 0;
			}
			Py_DECREF(sel);
		} else if (add_clause_queue.empty()) { // otherwise, call add_clause
			if (!py_callmethod_to_vec("add_clause",add_clause_queue,ext_clauses)) { // this should already load a clause into add_clause_queue
				return 0;
			}
		}

		if (!add_clause_queue.empty()) {
			// get item from queue
			res = *add_clause_queue.rbegin();
			// pop item
			add_clause_queue.pop_back();
			// some safety if user forgets to terminate with 0
			if (add_clause_queue.empty() && res != 0) {
				add_clause_queue.push_back(0);
			}
		}

		return res;
	}
};

//
//=============================================================================
static PyObject *py_minisatep_set_start(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int warm_start;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &warm_start))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	s->setStartMode((bool)warm_start);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	MinisatEP::vec<MinisatEP::Lit> cl;
	int max_var = -1;

	if (minisatep_iterate(c_obj, cl, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatep_declare_vars(s, max_var);

		bool res = s->addClause(cl);

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MinisatEP)
}

//
//=============================================================================
static PyObject *py_minisatep_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOi", &s_obj, &a_obj, &main_thread))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	MinisatEP::vec<MinisatEP::Lit> a;
	int max_var = -1;
	pyminisatep_callback_failed = false;

	if (minisatep_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatep_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		bool res = s->solve(a);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		if (pyminisatep_callback_failed || PyErr_Occurred())
			return NULL;

		PyObject *ret = PyBool_FromLong((long)res);
		return ret;
	} PYSAT_CATCH_OOM(MinisatEP)
}

//
//=============================================================================
static PyObject *py_minisatep_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int main_thread;
	int expect_interrupt;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &main_thread,
				&expect_interrupt))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	MinisatEP::vec<MinisatEP::Lit> a;
	int max_var = -1;
	pyminisatep_callback_failed = false;

	if (minisatep_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatep_declare_vars(s, max_var);

		if (expect_interrupt && s->get_external_propagator() != NULL) {
			PyErr_SetString(PyExc_NotImplementedError,
					"Interruptible solving with an external propagator is unsupported");
			return NULL;
		}

		MinisatEP::lbool res = MinisatEP::lbool((uint8_t)2);  // l_Undef
		if (expect_interrupt == 0) {
			PyOS_sighandler_t sig_save;
			if (main_thread) {
				sig_save = PyOS_setsig(SIGINT, sigint_handler);

				if (setjmp(env) != 0) {
					PyErr_SetString(SATError, "Caught keyboard interrupt");
					return NULL;
				}
			}

			res = s->solveLimited(a);

			if (main_thread)
				PyOS_setsig(SIGINT, sig_save);
		}
		else {
			Py_BEGIN_ALLOW_THREADS
			res = s->solveLimited(a);
			Py_END_ALLOW_THREADS
		}

		if (pyminisatep_callback_failed || PyErr_Occurred())
			return NULL;

		if (res != MinisatEP::lbool((uint8_t)2))  // l_Undef
			return PyBool_FromLong((long)!(MinisatEP::toInt(res)));

		Py_RETURN_NONE;  // return Python's None if l_Undef
	} PYSAT_CATCH_OOM(MinisatEP)
}

//
//=============================================================================
static PyObject *py_minisatep_propagate(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // assumptions
	int save_phases;
	int main_thread;

	if (!PyArg_ParseTuple(args, "OOii", &s_obj, &a_obj, &save_phases,
				&main_thread))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	MinisatEP::vec<MinisatEP::Lit> a;
	int max_var = -1;

	if (minisatep_iterate(a_obj, a, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatep_declare_vars(s, max_var);

		PyOS_sighandler_t sig_save;
		if (main_thread) {
			sig_save = PyOS_setsig(SIGINT, sigint_handler);

			if (setjmp(env) != 0) {
				PyErr_SetString(SATError, "Caught keyboard interrupt");
				return NULL;
			}
		}

		MinisatEP::vec<MinisatEP::Lit> p;
		pyminisatep_callback_failed = false;
		bool res = s->prop_check(a, p, save_phases);

		if (main_thread)
			PyOS_setsig(SIGINT, sig_save);

		if (pyminisatep_callback_failed || PyErr_Occurred())
			return NULL;

		PyObject *propagated = PyList_New(p.size());
		for (int i = 0; i < p.size(); ++i) {
			int l = MinisatEP::var(p[i]) * (MinisatEP::sign(p[i]) ? -1 : 1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(propagated, i, lit);
		}

		PyObject *ret = Py_BuildValue("nO", (Py_ssize_t)res, propagated);
		Py_DECREF(propagated);

		return ret;
	} PYSAT_CATCH_OOM(MinisatEP)
}

//
//=============================================================================
static PyObject *py_minisatep_setphases(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;  // polarities given as a list of integer literals

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	vector<int> p;
	int max_var = -1;

	if (pyiter_to_vector(p_obj, p, max_var) == false)
		return NULL;

	try {
		if (max_var > 0)
			minisatep_declare_vars(s, max_var);

		for (size_t i = 0; i < p.size(); ++i)
			s->setPolarity(abs(p[i]), MinisatEP::lbool(p[i] < 0));

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(MinisatEP)
}

//
//=============================================================================
static PyObject *py_minisatep_setacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *a_obj;  // activities given as a dictionary var -> float

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &a_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	vector<int>    vars;
	vector<double> acts;
	int            max_var = 0;

	if (!pydict_to_acts(a_obj, vars, acts, max_var))
		return NULL;

	try {
		if (max_var > 0)
			minisatep_declare_vars(s, max_var);

		s->setActivities(vars.empty() ? NULL : &vars[0],
				acts.empty() ? NULL : &acts[0], (int)vars.size());

		Py_RETURN_NONE;
	} PYSAT_CATCH_OOM(MinisatEP)
}

//
//=============================================================================
static PyObject *py_minisatep_getacts(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *v_obj;  // variables to report

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &v_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	vector<int> vars;

	if (!pyiter_to_vars(v_obj, vars))
		return NULL;

	vector<double> acts(vars.size());
	if (!vars.empty())
		s->getActivities(&vars[0], &acts[0], (int)vars.size());

	return acts_to_pylist(acts);
}

//
//=============================================================================
static PyObject *py_minisatep_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setConfBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_pbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	if (budget != 0 && budget != -1)  // it is 0 by default
		s->setPropBudget(budget);
	else
		s->budgetOff();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_interrupt(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	s->interrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_clearint(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	s->clearInterrupt();

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_core(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	MinisatEP::LSet *c = &(s->conflict);  // minisat's conflict

	PyObject *core = PyList_New(c->size());
	for (int i = 0; i < c->size(); ++i) {
		int l = MinisatEP::var((*c)[i]) * (MinisatEP::sign((*c)[i]) ? 1 : -1);
		PyObject *lit = pyint_from_cint(l);
		PyList_SetItem(core, i, lit);
	}

	if (c->size()) {
		PyObject *ret = Py_BuildValue("O", core);
		Py_DECREF(core);
		return ret;
	}

	Py_DECREF(core);
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	// minisat's model
	MinisatEP::vec<MinisatEP::lbool> *m = &(s->model);

	if (m->size()) {
		// l_True fails to work
		MinisatEP::lbool True = MinisatEP::lbool((uint8_t)0);

		PyObject *model = PyList_New(m->size() - 1);
		for (int i = 1; i < m->size(); ++i) {
			int l = i * ((*m)[i] == True ? 1 : -1);
			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	int nof_vars = s->nVars() - 1;  // 0 is a dummy variable

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_minisatep_nof_cls(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	int nof_cls = s->nClauses();

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_cls);
	return ret;
}

//
//=============================================================================
static PyObject *py_minisatep_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	delete s;
	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_acc_stats(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
#if PY_MAJOR_VERSION < 3
	MinisatEP::Solver *s = (MinisatEP::Solver *)PyCObject_AsVoidPtr(s_obj);
#else
	MinisatEP::Solver *s = (MinisatEP::Solver *)PyCapsule_GetPointer(s_obj, NULL);
#endif

	return Py_BuildValue("{s:n,s:n,s:n,s:n}",
		"restarts", (Py_ssize_t)s->starts,
		"conflicts", (Py_ssize_t)s->conflicts,
		"decisions", (Py_ssize_t)s->decisions,
		"propagations", (Py_ssize_t)s->propagations
	);
}

//
//=============================================================================
static PyObject *py_minisatep_pconn(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *p_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &p_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	PyExternalPropagatorEP *cprop = new PyExternalPropagatorEP(p_obj);
	Py_INCREF(p_obj);

	// if the propagator exposes callable has_clause(), use it to
	// distinguish between "no clause" and an actual empty external clause
	PyObject *has_clause = PyObject_GetAttrString(p_obj, "has_clause");
	if (has_clause != NULL) {
		if (PyCallable_Check(has_clause))
			cprop->combined_has_clause = false;
		Py_DECREF(has_clause);
	}
	else {
		PyErr_Clear();
	}

	s->connect_external_propagator(cprop);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_pdisconn(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	PyExternalPropagatorEP *cprop = (PyExternalPropagatorEP*)(s->get_external_propagator());

	if (cprop) {
		s->disconnect_external_propagator();
		cprop->pyprop_delete();
		delete cprop;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_penable(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	PyExternalPropagatorEP *cprop = (PyExternalPropagatorEP*)(s->get_external_propagator());

	if (cprop) {
		cprop->enable = true;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_pdisable(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	PyExternalPropagatorEP *cprop = (PyExternalPropagatorEP*)(s->get_external_propagator());

	if (cprop) {
		cprop->disable = true;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_pactive(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	PyExternalPropagatorEP *cprop = (PyExternalPropagatorEP*)(s->get_external_propagator());

	if (cprop && !cprop->passive)
		Py_RETURN_TRUE;
	else
		Py_RETURN_FALSE;
}

//
//=============================================================================
static PyObject *py_minisatep_vobserve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int var;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &var))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	pyminisatep_callback_failed = false;

	// declare the variable if not yet known
	minisatep_declare_vars(s, abs(var));

	s->add_observed_var(var);

	if (pyminisatep_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_vignore(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int var;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &var))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	pyminisatep_callback_failed = false;

	// declare the variable if not yet known
	minisatep_declare_vars(s, abs(var));

	s->remove_observed_var(var);

	if (pyminisatep_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_vreset(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);
	pyminisatep_callback_failed = false;

	s->reset_observed_vars();

	if (pyminisatep_callback_failed || PyErr_Occurred())
		return NULL;

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_minisatep_isdeclit(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int lit;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &lit))
		return NULL;

	// get pointer to solver
	MinisatEP::Solver *s = (MinisatEP::Solver *)pyobj_to_void(s_obj);

	// declare the variable if not yet known
	minisatep_declare_vars(s, abs(lit));

	if (s->is_decision(lit))
		Py_RETURN_TRUE;
	else
		Py_RETURN_FALSE;
}
#endif  // WITH_MINISATEP

// API for Kissat 4.0.4
//=============================================================================
#ifdef WITH_KISSAT404
// Structure to track number of variables
typedef struct {
	kissat *solver;
	int max_var;
} kissat_wrapper;

static PyObject *py_kissat404_new(PyObject *self, PyObject *args)
{
	kissat_wrapper *w = (kissat_wrapper *)malloc(sizeof(kissat_wrapper));
	if (w == NULL) {
		PyErr_SetString(PyExc_RuntimeError, "Cannot allocate wrapper.");
		return NULL;
	}

	w->solver = kissat_init();
	w->max_var = 0;

	if (w->solver == NULL) {
		free(w);
		PyErr_SetString(PyExc_RuntimeError,
				"Cannot create a new solver.");
		return NULL;
	}

	return void_to_pyobj((void *)w);
}

//
//=============================================================================
static PyObject *py_kissat404_add_cl(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	PyObject *c_obj;

	if (!PyArg_ParseTuple(args, "OO", &s_obj, &c_obj))
		return NULL;

	// get pointer to solver wrapper
	kissat_wrapper *w = (kissat_wrapper *)pyobj_to_void(s_obj);

	// clause iterator
	PyObject *i_obj = PyObject_GetIter(c_obj);
	if (i_obj == NULL) {
		PyErr_SetString(PyExc_RuntimeError,
				"Clause does not seem to be an iterable object.");
		return NULL;
	}

	PyObject *l_obj;
	while ((l_obj = PyIter_Next(i_obj)) != NULL) {
		if (!pyint_check(l_obj)) {
			Py_DECREF(l_obj);
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_TypeError, "integer expected");
			return NULL;
		}

		int l = pyint_to_cint(l_obj);
		Py_DECREF(l_obj);

		if (l == 0) {
			Py_DECREF(i_obj);
			PyErr_SetString(PyExc_ValueError, "non-zero integer expected");
			return NULL;
		}

		kissat_add(w->solver, l);

		// track max variable
		int var = abs(l);
		if (var > w->max_var)
			w->max_var = var;
	}

	kissat_add(w->solver, 0);
	Py_DECREF(i_obj);

	PyObject *ret = PyBool_FromLong((long)true);
	return ret;
}

//
//=============================================================================
static PyObject *py_kissat404_solve(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int main_thread;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &main_thread))
		return NULL;

	// get pointer to solver wrapper
	kissat_wrapper *w = (kissat_wrapper *)pyobj_to_void(s_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	int res = kissat_solve(w->solver);
	bool sat = (res == 10);

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PyObject *ret = PyBool_FromLong((long)sat);
	return ret;
}

//
//=============================================================================
static PyObject *py_kissat404_solve_lim(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int main_thread;

	if (!PyArg_ParseTuple(args, "Oi", &s_obj, &main_thread))
		return NULL;

	// get pointer to solver wrapper
	kissat_wrapper *w = (kissat_wrapper *)pyobj_to_void(s_obj);

	PyOS_sighandler_t sig_save;
	if (main_thread) {
		sig_save = PyOS_setsig(SIGINT, sigint_handler);

		if (setjmp(env) != 0) {
			PyErr_SetString(SATError, "Caught keyboard interrupt");
			return NULL;
		}
	}

	int res = kissat_solve(w->solver);
	// 10 = SAT, 20 = UNSAT, 0 = unknown/interrupted
	res = (res == 10 ? 1 : (res == 20 ? -1 : 0));

	if (main_thread)
		PyOS_setsig(SIGINT, sig_save);

	PyObject *ret = pyint_from_cint(res);
	return ret;
}

//
//=============================================================================
static PyObject *py_kissat404_cbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver wrapper
	kissat_wrapper *w = (kissat_wrapper *)pyobj_to_void(s_obj);

	if (budget > 0)
		kissat_set_conflict_limit(w->solver, (unsigned)budget);
	else
		kissat_set_conflict_limit(w->solver, 0);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_kissat404_dbudget(PyObject *self, PyObject *args)
{
	PyObject *s_obj;
	int64_t budget;

	if (!PyArg_ParseTuple(args, "Ol", &s_obj, &budget))
		return NULL;

	// get pointer to solver wrapper
	kissat_wrapper *w = (kissat_wrapper *)pyobj_to_void(s_obj);

	if (budget > 0)
		kissat_set_decision_limit(w->solver, (unsigned)budget);
	else
		kissat_set_decision_limit(w->solver, 0);

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_kissat404_model(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver wrapper
	kissat_wrapper *w = (kissat_wrapper *)pyobj_to_void(s_obj);

	int maxvar = w->max_var;
	if (maxvar) {
		PyObject *model = PyList_New(maxvar);
		for (int i = 1; i <= maxvar; ++i) {
			int val = kissat_value(w->solver, i);
			int l = (val > 0) ? i : -i;

			PyObject *lit = pyint_from_cint(l);
			PyList_SetItem(model, i - 1, lit);
		}

		PyObject *ret = Py_BuildValue("O", model);
		Py_DECREF(model);
		return ret;
	}

	Py_RETURN_NONE;
}

//
//=============================================================================
static PyObject *py_kissat404_nof_vars(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver wrapper
	kissat_wrapper *w = (kissat_wrapper *)pyobj_to_void(s_obj);

	int nof_vars = w->max_var;

	PyObject *ret = Py_BuildValue("n", (Py_ssize_t)nof_vars);
	return ret;
}

//
//=============================================================================
static PyObject *py_kissat404_del(PyObject *self, PyObject *args)
{
	PyObject *s_obj;

	if (!PyArg_ParseTuple(args, "O", &s_obj))
		return NULL;

	// get pointer to solver wrapper
	kissat_wrapper *w = (kissat_wrapper *)pyobj_to_void(s_obj);

	if (w) {
		if (w->solver)
			kissat_release(w->solver);
		free(w);
	}

	Py_RETURN_NONE;
}
#endif  // WITH_KISSAT404

}  // extern "C"
