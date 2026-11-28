// Copyright 2023 The Dawn & Tint Authors
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this
//    list of conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice,
//    this list of conditions and the following disclaimer in the documentation
//    and/or other materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its
//    contributors may be used to endorse or promote products derived from
//    this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
// OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#ifndef SRC_TINT_LANG_SPIRV_WRITER_RAISE_BUILTIN_POLYFILL_H_
#define SRC_TINT_LANG_SPIRV_WRITER_RAISE_BUILTIN_POLYFILL_H_

// tint-tbdr: begin spirv-msaa-input-attachment-per-binding-include
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "src/tint/api/common/binding_point.h"
// tint-tbdr: end spirv-msaa-input-attachment-per-binding-include
#include "src/tint/lang/spirv/writer/common/options.h"
#include "src/tint/utils/result.h"

// Forward declarations.
namespace tint::core::ir {
class Module;
// tint-tbdr: begin spirv-msaa-input-attachment-per-binding-include
class Value;
class Var;
// tint-tbdr: end spirv-msaa-input-attachment-per-binding-include
}  // namespace tint::core::ir

namespace tint::spirv::writer::raise {

struct PolyfillConfig {
    bool disable_robustness = false;
    bool use_vulkan_memory_model = false;
    SpvVersion version = SpvVersion::kSpv13;
    bool texture_sample_compare_depth_cube_array = false;
    bool texture_sample_compare_2d_polyfill = false;
    bool cooperative_matrix_stride_is_matrix_elements = false;
    bool replace_workgroup_atomic_store_with_exchange = false;
    bool rerun = false;
    // tint-tbdr: begin spirv-msaa-input-attachment-config
    /// Set to `true` if input attachments should be multisampled.
    bool multisampled_input_attachment = false;
    // tint-tbdr: end spirv-msaa-input-attachment-config
    // tint-tbdr: begin spirv-msaa-input-attachment-per-binding-config
    /// The module-scope input attachment variables that are multisampled. Raise selects them
    /// with `MultisampledInputAttachmentVars()` from their WGSL source binding points before
    /// BindingRemapper runs, so a remap can never move another variable onto a listed point.
    /// See `Options::multisampled_input_attachments`.
    std::unordered_set<const core::ir::Var*> multisampled_input_attachments{};
    // tint-tbdr: end spirv-msaa-input-attachment-per-binding-config
};

// tint-tbdr: begin spirv-msaa-input-attachment-per-binding-resolve
/// How one input attachment value is sampled.
struct InputAttachmentSampling {
    /// `true` when the value is lowered to a multisampled `SubpassData` image.
    bool multisampled = false;
    /// The binding point of the module-scope input attachment variable the value comes from.
    std::optional<BindingPoint> binding_point;
};

/// The sampling of every value that holds an input attachment (or a pointer to one), keyed by the
/// value.
using InputAttachmentSamplingMap =
    std::unordered_map<const core::ir::Value*, InputAttachmentSampling>;

/// @param module the module to search
/// @param multisampled_binding_points binding points of multisampled input attachments
/// @returns the module-scope input attachment variables of @p module whose binding point, as the
/// module currently holds it, is in @p multisampled_binding_points. The writer calls this on the
/// module before BindingRemapper runs, with the WGSL source binding points of
/// `Options::multisampled_input_attachments`.
std::unordered_set<const core::ir::Var*> MultisampledInputAttachmentVars(
    const core::ir::Module& module,
    const std::vector<BindingPoint>& multisampled_binding_points);

/// Determines, per value, whether each input attachment in @p module is multisampled, and checks
/// every `inputAttachmentLoad` call against the input attachment it reads.
///
/// A module-scope input attachment variable is multisampled when @p all_multisampled is `true` or
/// it is in @p multisampled_vars. The sampling flows from each variable to its loads, lets and
/// accesses, and through user-function calls into the callee parameters. A value that no
/// variable reaches (for example, a parameter of a function that is never called) is
/// multisampled exactly when @p all_multisampled is `true`; its loads are checked against that
/// only when @p check_unreached is `true`.
///
/// @param module the module to analyze
/// @param all_multisampled `true` when every input attachment is multisampled
/// @param multisampled_vars the multisampled module-scope input attachment variables
/// @param check_unreached `true` to also check loads on values that no variable reaches
/// @returns the sampling of each input attachment value, or a failure when a function parameter
/// receives both multisampled and single-sampled input attachments, or when an
/// `inputAttachmentLoad` call's arity does not match its input attachment (two arguments require
/// a multisampled input attachment, one argument a single-sampled one)
Result<InputAttachmentSamplingMap> ResolveInputAttachmentSampling(
    const core::ir::Module& module,
    bool all_multisampled,
    const std::unordered_set<const core::ir::Var*>& multisampled_vars,
    bool check_unreached);
// tint-tbdr: end spirv-msaa-input-attachment-per-binding-resolve

/// BuiltinPolyfill is a transform that replaces calls to builtins with polyfills and calls to
/// SPIR-V backend intrinsic functions. It replaces core types with SPIR-V specific types at the
/// same time to produce valid IR (e.g. texture types to spirv.image).
/// @param module the module to transform
/// @param config the configuration used in the polyfill function
/// @returns success or failure
Result<SuccessType> BuiltinPolyfill(core::ir::Module& module, PolyfillConfig config);

}  // namespace tint::spirv::writer::raise

#endif  // SRC_TINT_LANG_SPIRV_WRITER_RAISE_BUILTIN_POLYFILL_H_
