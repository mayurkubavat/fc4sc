/******************************************************************************

   Copyright 2003-2018 AMIQ Consulting s.r.l.
   Copyright 2020 NVIDIA Corporation

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.

******************************************************************************/
/******************************************************************************
   Original Authors: Teodor Vasilache and Dragos Dospinescu,
                     AMIQ Consulting s.r.l. (contributors@amiq.com)

               Date: 2018-Feb-20
******************************************************************************/

/*!
 \file fc.hpp
 \brief Library entry point. Must always be include to use FC4SC.

  Includes all the necessary headers and helpers for FC4SC to work:

    - \link fc4sc::covergroup \endlink definition
    - \link fc4sc::coverpoint \endlink definition
    - \link fc4sc::cross \endlink definition
    - \link fc4sc::bin \endlink / \link fc4sc::illegal_bin \endlink definition

 */

#ifndef FC4SC_HPP
#define FC4SC_HPP

#include "fc4sc_type_traits.hpp"
#include "fc4sc_base.hpp"
#include "fc4sc_master.hpp"
#include "fc4sc_intervals.hpp"
#include "fc4sc_options.hpp"
#include "fc4sc_binsof.hpp"
#include "fc4sc_bin.hpp"
#include "fc4sc_coverpoint.hpp"
#include "fc4sc_cross.hpp"
#include "fc4sc_covergroup.hpp"
#include "fc4sc_scope.hpp"
#include "xml_printer.hpp"
#include "fc4sc_coverage_db.hpp"
#include "fc4sc_report.hpp"

#ifndef FC4SC_NO_GLOBAL_USING
using fc4sc::interval;
using fc4sc::bin;
using fc4sc::bin_array;
using fc4sc::default_bin;
using fc4sc::default_bin_array;
using fc4sc::binsof;
using fc4sc::ignore_bin;
using fc4sc::illegal_bin;
using fc4sc::wildcard;
using fc4sc::wildcard_values;
using fc4sc::coverpoint;
using fc4sc::cross;
using fc4sc::covergroup;
using fc4sc::trans;
using fc4sc::transition_bin;
using fc4sc::transition_bin_array;
using fc4sc::illegal_transition_bin;
using fc4sc::ignore_transition_bin;
using fc4sc::default_sequence_bin;
using fc4sc::cross_bin;
using fc4sc::cross_bin_array;
using fc4sc::ignore_cross_bin;
using fc4sc::illegal_cross_bin;
using fc4sc::default_cross_bin;
using fc4sc::cross_iff;
using fc4sc::cross_with;
using fc4sc::CrossValType;
using fc4sc::CrossQueueType;
using fc4sc::typed_covergroup;
using fc4sc::fc4sc_type_traits;
using fc4sc::fc4sc_enum_traits;
using fc4sc::half_open_interval;
using fc4sc::tolerance;
using fc4sc::percent_tolerance;
using fc4sc::uncovered_bin_info;
#endif /* FC4SC_NO_GLOBAL_USING */

#endif /* FC4SC_HPP */
