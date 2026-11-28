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

#include "gmock/gmock.h"
// tint-tbdr: begin spirv-msaa-input-attachment-can-generate-test
#include "src/tint/lang/core/type/input_attachment.h"
// tint-tbdr: end spirv-msaa-input-attachment-can-generate-test
#include "src/tint/lang/core/type/struct.h"
#include "src/tint/lang/spirv/writer/common/helper_test.h"
#include "src/tint/utils/internal_limits.h"

namespace tint::spirv::writer {
namespace {

using namespace tint::core::fluent_types;     // NOLINT
using namespace tint::core::number_suffixes;  // NOLINT

TEST_F(SpirvWriterTest, ModuleHeader) {
    auto* eb = b.ComputeFunction("main");
    b.Append(eb->Block(), [&] { b.Return(eb); });

    auto result = Generate();
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpCapability Shader");
    EXPECT_INST("OpMemoryModel Logical GLSL450");
}

TEST_F(SpirvWriterTest, ModuleHeader_VulkanMemoryModel) {
    Options opts;
    opts.extensions.use_vulkan_memory_model = true;

    auto* eb = b.ComputeFunction("main");
    b.Append(eb->Block(), [&] { b.Return(eb); });

    auto result = Generate(opts);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpExtension \"SPV_KHR_vulkan_memory_model\"");
    EXPECT_INST("OpCapability VulkanMemoryModel");
    EXPECT_INST("OpCapability VulkanMemoryModelDeviceScope");
    EXPECT_INST("OpMemoryModel Logical Vulkan");
}

TEST_F(SpirvWriterTest, ViewIndex) {
    auto* view_index = b.FunctionParam("view_index", ty.u32());
    view_index->SetBuiltin(core::BuiltinValue::kViewIndex);

    auto* ep = b.Function("main", ty.vec4f(), core::ir::Function::PipelineStage::kVertex);
    ep->SetParams({view_index});
    ep->SetReturnAttributes({.builtin = core::BuiltinValue::kPosition});
    b.Append(ep->Block(), [&] {
        b.Let("view", view_index);
        b.Return(ep, b.Zero(ty.vec4f()));
    });

    auto result = Generate();
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpExtension \"SPV_KHR_multiview\"");
    EXPECT_INST("OpCapability MultiView");
    EXPECT_INST("BuiltIn ViewIndex");
}

TEST_F(SpirvWriterTest, CanGenerate_SubgroupMatrixRequiresVulkanMemoryModel) {
    core::ir::Var* v = nullptr;
    b.Append(mod.root_block,
             [&] { v = b.Var(ty.ptr<private_>(ty.subgroup_matrix_result(ty.f32(), 8, 8))); });

    auto* ep = b.ComputeFunction("main");
    b.Append(ep->Block(), [&] {
        b.Let("x", v);
        b.Return(ep);
    });

    Options options;
    options.extensions.use_vulkan_memory_model = false;
    options.entry_point_name = "main";
    auto result = Generate(options);
    ASSERT_NE(result, Success);
    EXPECT_THAT(result.Failure().reason,
                testing::HasSubstr("using subgroup matrices requires the Vulkan Memory Model"));
}

// tint-tbdr: begin spirv-msaa-input-attachment-can-generate-test
TEST_F(SpirvWriterTest, CanGenerate_InputAttachmentLoadExplicitSampleRequiresOption) {
    auto* dce = b.Var("dce", ty.ptr(core::AddressSpace::kStorage, ty.vec4f()));
    dce->SetBindingPoint(0, 1);
    mod.root_block->Append(dce);

    auto* ia = b.Var("ia", ty.ptr(core::AddressSpace::kHandle,
                                   ty.Get<core::type::InputAttachment>(ty.f32()),
                                   core::Access::kRead));
    ia->SetBindingPoint(1, 0);
    ia->SetInputAttachmentIndex(0);
    mod.root_block->Append(ia);

    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        auto* color = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia), 0_u);
        b.Store(dce, color);
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachment = false;
    auto result = Generate(options);
    ASSERT_NE(result, Success);
    EXPECT_EQ(result.Failure().reason,
              "multisampled inputAttachmentLoad on a single-sampled input_attachment at @group(1) "
              "@binding(0) requires the multisampled_input_attachment option or its binding "
              "point in multisampled_input_attachments");
}

TEST_F(SpirvWriterTest, CanGenerate_MultisampledInputAttachmentLoadRequiresExplicitSample) {
    auto* dce = b.Var("dce", ty.ptr(core::AddressSpace::kStorage, ty.vec4f()));
    dce->SetBindingPoint(0, 1);
    mod.root_block->Append(dce);

    auto* ia = b.Var("ia", ty.ptr(core::AddressSpace::kHandle,
                                   ty.Get<core::type::InputAttachment>(ty.f32()),
                                   core::Access::kRead));
    ia->SetBindingPoint(1, 0);
    ia->SetInputAttachmentIndex(0);
    mod.root_block->Append(ia);

    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        auto* color = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia));
        b.Store(dce, color);
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachment = true;
    auto result = Generate(options);
    ASSERT_NE(result, Success);
    EXPECT_EQ(result.Failure().reason,
              "inputAttachmentLoad on a multisampled input_attachment at @group(1) @binding(0) "
              "requires an explicit sample index");
}
// tint-tbdr: end spirv-msaa-input-attachment-can-generate-test

// tint-tbdr: begin spirv-msaa-input-attachment-per-binding-can-generate-test
/// Fixture helpers for the per-binding multisampled input attachment tests.
class SpirvWriterInputAttachmentTest : public SpirvWriterTest {
  protected:
    core::ir::Var* dce = nullptr;

    void SetUp() override {
        SpirvWriterTest::SetUp();
        dce = b.Var("dce", ty.ptr(core::AddressSpace::kStorage, ty.vec4f()));
        dce->SetBindingPoint(0, 0);
        mod.root_block->Append(dce);
    }

    core::ir::Var* InputAttachment(uint32_t group, uint32_t binding, uint32_t index) {
        auto* ia = b.Var("ia_" + std::to_string(group) + "_" + std::to_string(binding),
                         ty.ptr(core::AddressSpace::kHandle,
                                ty.Get<core::type::InputAttachment>(ty.f32()),
                                core::Access::kRead));
        ia->SetBindingPoint(group, binding);
        ia->SetInputAttachmentIndex(index);
        mod.root_block->Append(ia);
        return ia;
    }

    /// @returns the number of occurrences of @p needle in the SPIR-V disassembly
    size_t CountInOutput(const std::string& needle) const {
        size_t count = 0;
        for (size_t pos = output_.find(needle); pos != std::string::npos;
             pos = output_.find(needle, pos + needle.size())) {
            count++;
        }
        return count;
    }
};

TEST_F(SpirvWriterInputAttachmentTest, ModuleWideFlag_Multisampled) {
    auto* ia = InputAttachment(1, 0, 0);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        b.Store(dce, b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia), 0_u));
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachment = true;
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 1 2 Unknown");
    EXPECT_EQ(CountInOutput("OpTypeImage"), 1u) << output_;
    EXPECT_EQ(CountInOutput(" Sample "), 1u) << output_;
}

TEST_F(SpirvWriterInputAttachmentTest, ModuleWideFlagUnset_SingleSampled) {
    auto* ia = InputAttachment(1, 0, 0);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        b.Store(dce, b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia)));
        b.Return(ep);
    });

    Options options;
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 0 2 Unknown");
    EXPECT_EQ(CountInOutput(" Sample "), 0u) << output_;
}

TEST_F(SpirvWriterInputAttachmentTest, List_Multisampled) {
    auto* ia = InputAttachment(1, 0, 0);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        b.Store(dce, b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia), 0_u));
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachments = {{1, 0}};
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 1 2 Unknown");
    EXPECT_EQ(CountInOutput("OpTypeImage"), 1u) << output_;
    EXPECT_EQ(CountInOutput(" Sample "), 1u) << output_;
}

TEST_F(SpirvWriterInputAttachmentTest, List_MixedSameType) {
    auto* ia_ms = InputAttachment(1, 0, 0);
    auto* ia_ss = InputAttachment(1, 1, 1);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        auto* ms = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ms), 0_u);
        auto* ss = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ss));
        b.Store(dce, b.Add(ms, ss));
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachments = {{1, 0}};
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 1 2 Unknown");
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 0 2 Unknown");
    EXPECT_EQ(CountInOutput("OpTypeImage"), 2u) << output_;
    EXPECT_EQ(CountInOutput("OpImageRead"), 2u) << output_;
    // Only the multisampled load carries the Sample image operand.
    EXPECT_EQ(CountInOutput(" Sample "), 1u) << output_;
}

TEST_F(SpirvWriterInputAttachmentTest, List_MixedThroughHelper) {
    auto* ia_ms = InputAttachment(1, 0, 0);
    auto* ia_ss = InputAttachment(1, 1, 1);

    auto* t = b.FunctionParam("t", ty.Get<core::type::InputAttachment>(ty.f32()));
    auto* s = b.FunctionParam("s", ty.u32());
    auto* helper = b.Function("helper", ty.vec4f());
    helper->SetParams({t, s});
    b.Append(helper->Block(), [&] {
        b.Return(helper, b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, t, s));
    });

    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        auto* ms = b.Call(ty.vec4f(), helper, b.Load(ia_ms), 0_u);
        auto* ss = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ss));
        b.Store(dce, b.Add(ms, ss));
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachments = {{1, 0}};
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 1 2 Unknown");
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 0 2 Unknown");
    EXPECT_EQ(CountInOutput(" Sample "), 1u) << output_;
}

TEST_F(SpirvWriterInputAttachmentTest, List_UsesSourceBindingPoints) {
    // The list holds WGSL source binding points; the writer translates them through the
    // `bindings` remap before lowering.
    auto* ia_ms = InputAttachment(1, 0, 0);
    auto* ia_ss = InputAttachment(1, 1, 1);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        auto* ms = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ms), 0_u);
        auto* ss = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ss));
        b.Store(dce, b.Add(ms, ss));
        b.Return(ep);
    });

    Options options;
    // Swap the two input attachments' bindings, so a list keyed to the remapped binding points
    // would select the wrong attachment.
    options.bindings.input_attachment[{1, 0}] = {1, 1};
    options.bindings.input_attachment[{1, 1}] = {1, 0};
    options.multisampled_input_attachments = {{1, 0}};
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_EQ(CountInOutput("OpTypeImage"), 2u) << output_;
    EXPECT_EQ(CountInOutput(" Sample "), 1u) << output_;
}

TEST_F(SpirvWriterInputAttachmentTest, List_ListedLoadRequiresSampleIndex) {
    auto* ia_ms = InputAttachment(1, 0, 0);
    auto* ia_ss = InputAttachment(1, 1, 1);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        // The single-sampled load is fine; the listed one is read without a sample index.
        auto* ss = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ss));
        auto* ms = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ms));
        b.Store(dce, b.Add(ms, ss));
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachments = {{1, 0}};
    auto result = Generate(options);
    ASSERT_NE(result, Success);
    EXPECT_EQ(result.Failure().reason,
              "inputAttachmentLoad on a multisampled input_attachment at @group(1) @binding(0) "
              "requires an explicit sample index");
}

TEST_F(SpirvWriterInputAttachmentTest, List_UnlistedLoadRejectsSampleIndex) {
    auto* ia_ms = InputAttachment(1, 0, 0);
    auto* ia_ss = InputAttachment(1, 1, 1);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        auto* ms = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ms), 0_u);
        auto* ss = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ss), 0_u);
        b.Store(dce, b.Add(ms, ss));
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachments = {{1, 0}};
    auto result = Generate(options);
    ASSERT_NE(result, Success);
    EXPECT_EQ(result.Failure().reason,
              "multisampled inputAttachmentLoad on a single-sampled input_attachment at @group(1) "
              "@binding(1) requires the multisampled_input_attachment option or its binding "
              "point in multisampled_input_attachments");
}

TEST_F(SpirvWriterInputAttachmentTest, List_ParameterReceivesBothKinds) {
    auto* ia_ms = InputAttachment(1, 0, 0);
    auto* ia_ss = InputAttachment(1, 1, 1);

    auto* t = b.FunctionParam("t", ty.Get<core::type::InputAttachment>(ty.f32()));
    auto* helper = b.Function("helper", ty.vec4f());
    helper->SetParams({t});
    b.Append(helper->Block(), [&] {
        b.Return(helper, b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, t));
    });

    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        auto* ms = b.Call(ty.vec4f(), helper, b.Load(ia_ms));
        auto* ss = b.Call(ty.vec4f(), helper, b.Load(ia_ss));
        b.Store(dce, b.Add(ms, ss));
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachments = {{1, 0}};
    auto result = Generate(options);
    ASSERT_NE(result, Success);
    EXPECT_EQ(result.Failure().reason,
              "a function parameter receives both a multisampled input_attachment at @group(1) "
              "@binding(0) and a single-sampled input_attachment at @group(1) @binding(1); the "
              "SPIR-V backend cannot lower it to one image type");
}
TEST_F(SpirvWriterInputAttachmentTest, List_RemapOntoUndeclaredListedPoint) {
    // The list names (1, 5), which this module does not declare. The single-sampled input
    // attachment at (1, 1) is remapped onto (1, 5); it must stay single-sampled, because the
    // list is matched against source binding points before the remap.
    auto* ia_ss = InputAttachment(1, 1, 0);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        b.Store(dce, b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ss)));
        b.Return(ep);
    });

    Options options;
    options.bindings.input_attachment[{1, 1}] = {1, 5};
    options.multisampled_input_attachments = {{1, 5}};
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 0 2 Unknown");
    EXPECT_EQ(CountInOutput("OpTypeImage"), 1u) << output_;
    EXPECT_EQ(CountInOutput(" Sample "), 0u) << output_;
    EXPECT_INST("OpDecorate %ia_1_1 Binding 5");
}

TEST_F(SpirvWriterInputAttachmentTest, List_RemapOntoListedSourcePoint) {
    // The multisampled input attachment at (1, 0) moves to (1, 7), and the single-sampled one at
    // (1, 1) moves onto (1, 0), the listed source point. Each keeps its own sampling.
    auto* ia_ms = InputAttachment(1, 0, 0);
    auto* ia_ss = InputAttachment(1, 1, 1);
    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        auto* ms = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ms), 0_u);
        auto* ss = b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ss));
        b.Store(dce, b.Add(ms, ss));
        b.Return(ep);
    });

    Options options;
    options.bindings.input_attachment[{1, 0}] = {1, 7};
    options.bindings.input_attachment[{1, 1}] = {1, 0};
    options.multisampled_input_attachments = {{1, 0}};
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 1 2 Unknown");
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 0 2 Unknown");
    EXPECT_EQ(CountInOutput(" Sample "), 1u) << output_;
    EXPECT_INST("OpDecorate %ia_1_0 Binding 7");
    EXPECT_INST("OpDecorate %ia_1_1 Binding 0");
}

TEST_F(SpirvWriterInputAttachmentTest, List_DeadHelperIsNotChecked) {
    // A helper that is never called reads its parameter with the 2-arg load. No module-scope
    // variable reaches the parameter, so CanGenerate does not check it, and SingleEntryPoint
    // removes the helper before lowering.
    auto* ia_ms = InputAttachment(1, 0, 0);

    auto* t = b.FunctionParam("t", ty.Get<core::type::InputAttachment>(ty.f32()));
    auto* s = b.FunctionParam("s", ty.u32());
    auto* dead = b.Function("dead", ty.vec4f());
    dead->SetParams({t, s});
    b.Append(dead->Block(), [&] {
        b.Return(dead, b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, t, s));
    });

    auto* ep = b.Function("main", ty.void_(), core::ir::Function::PipelineStage::kFragment);
    b.Append(ep->Block(), [&] {
        b.Store(dce, b.Call(ty.vec4f(), core::BuiltinFn::kInputAttachmentLoad, b.Load(ia_ms), 0_u));
        b.Return(ep);
    });

    Options options;
    options.multisampled_input_attachments = {{1, 0}};
    ASSERT_EQ(Generate(options), Success) << output_;
    EXPECT_INST("OpTypeImage %float SubpassData 0 0 1 2 Unknown");
    EXPECT_EQ(CountInOutput(" Sample "), 1u) << output_;
}
// tint-tbdr: end spirv-msaa-input-attachment-per-binding-can-generate-test

TEST_F(SpirvWriterTest, EntryPoint_InputLocation_ExceedsMax) {
    auto* f = b.FragmentFunction("my_func", ty.void_());
    auto* p = b.FunctionParam("p", ty.f32());
    p->SetLocation(4096);
    f->SetParams({p});

    b.Append(f->Block(), [&] { b.Return(f); });

    Options options;
    options.entry_point_name = "my_func";
    auto res = Generate(options);
    ASSERT_NE(res, Success);
    EXPECT_EQ(res.Failure().reason, "location(4096) exceeds the maximum allowed value of '4095'");
}

TEST_F(SpirvWriterTest, EntryPoint_OutputLocation_ExceedsMax) {
    auto* f = b.FragmentFunction("my_func", ty.f32());
    f->SetReturnLocation(4096);

    b.Append(f->Block(), [&] { b.Return(f, 1.0_f); });

    Options options;
    options.entry_point_name = "my_func";
    auto res = Generate(options);
    ASSERT_NE(res, Success);
    EXPECT_EQ(res.Failure().reason, "location(4096) exceeds the maximum allowed value of '4095'");
}

TEST_F(SpirvWriterTest, Unreachable) {
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {
        auto* loop = b.Loop();
        b.Append(loop->Body(), [&] {
            auto* ifelse = b.If(true);
            b.Append(ifelse->True(), [&] {  //
                b.Continue(loop);
            });
            b.Append(ifelse->False(), [&] {  //
                b.Continue(loop);
            });
            b.Unreachable();

            b.Append(loop->Continuing(), [&] {  //
                b.NextIteration(loop);
            });
        });
        b.Return(func);
    });

    Options options;
    options.disable_robustness = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
       %main = OpFunction %void None %3
          %4 = OpLabel
               OpBranch %7
          %7 = OpLabel
               OpLoopMerge %8 %6 None
               OpBranch %5
          %5 = OpLabel
               OpSelectionMerge %9 None
               OpBranchConditional %true %10 %11
         %10 = OpLabel
               OpBranch %6
         %11 = OpLabel
               OpBranch %6
          %9 = OpLabel
               OpUnreachable
          %6 = OpLabel
               OpBranch %7
          %8 = OpLabel
               OpReturn
               OpFunctionEnd
)");
}

// Test that we fail gracefully when a function has too many parameters.
// See crbug.com/354748060.
TEST_F(SpirvWriterTest, TooManyFunctionParameters) {
    Vector<core::ir::FunctionParam*, 256> params;
    Vector<core::ir::Value*, 256> args;
    for (uint32_t i = 0; i < 256; i++) {
        params.Push(b.FunctionParam(ty.i32()));
        args.Push(b.Zero(ty.i32()));
    }
    auto* func = b.Function("foo", ty.void_());
    func->SetParams(std::move(params));
    b.Append(func->Block(), [&] {  //
        b.Return(func);
    });

    auto* ep = b.ComputeFunction("main");
    b.Append(ep->Block(), [&] {
        b.Call(func, args);
        b.Return(ep);
    });

    auto result = Generate();
    ASSERT_NE(result, Success);
    EXPECT_THAT(result.Failure().reason,
                testing::HasSubstr(
                    "Function 'foo' has more than 255 parameters after running Tint transforms"));
}

TEST_F(SpirvWriterTest, EntryPointName_Remapped) {
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {  //
        b.Return(func);
    });

    Options options;
    options.remapped_entry_point_name = "my_entry_point";
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpEntryPoint GLCompute %main \"my_entry_point\"");
}

TEST_F(SpirvWriterTest, EntryPointName_NotRemapped) {
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {  //
        b.Return(func);
    });

    Options options;
    options.remapped_entry_point_name = "";
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpEntryPoint GLCompute %main \"main\"");
}

TEST_F(SpirvWriterTest, EntryPoint_FunctionVar_Spirv1p3) {
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {  //
        b.Var("x", 0_u);
        b.Return(func);
    });

    Options options;
    options.remapped_entry_point_name = "";
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpEntryPoint GLCompute %main \"main\"\n");
}

TEST_F(SpirvWriterTest, EntryPoint_FunctionVar_Spirv1p4) {
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {  //
        b.Var("x", 0_u);
        b.Return(func);
    });

    Options options;
    options.remapped_entry_point_name = "";
    options.spirv_version = SpvVersion::kSpv14;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpEntryPoint GLCompute %main \"main\"\n");
}

TEST_F(SpirvWriterTest, EntryPoint_StorageVar_Spirv1p3) {
    auto* v = b.Var("v", core::AddressSpace::kStorage, ty.u32(), core::Access::kReadWrite);
    mod.root_block->Append(v);
    v->SetBindingPoint(0, 0);
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {  //
        b.Load(v);
        b.Return(func);
    });

    Options options;
    options.remapped_entry_point_name = "";
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpEntryPoint GLCompute %main \"main\"\n");
}

TEST_F(SpirvWriterTest, EntryPoint_StorageVar_Spirv1p4) {
    auto* v = b.Var("v", core::AddressSpace::kStorage, ty.u32(), core::Access::kReadWrite);
    mod.root_block->Append(v);
    v->SetBindingPoint(0, 0);
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {  //
        b.Load(v);
        b.Return(func);
    });

    Options options;
    options.remapped_entry_point_name = "";
    options.spirv_version = SpvVersion::kSpv14;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpEntryPoint GLCompute %main \"main\" %1");
}

TEST_F(SpirvWriterTest, EntryPoint_StorageVar_CalledFunction_Spirv1p4) {
    auto* v = b.Var("v", core::AddressSpace::kStorage, ty.u32(), core::Access::kReadWrite);
    mod.root_block->Append(v);
    v->SetBindingPoint(0, 0);
    auto* foo = b.Function("foo", ty.void_());
    b.Append(foo->Block(), [&] {  //
        b.Load(v);
        b.Return(foo);
    });
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {  //
        b.Call(foo);
        b.Return(func);
    });

    Options options;
    options.remapped_entry_point_name = "";
    options.spirv_version = SpvVersion::kSpv14;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpEntryPoint GLCompute %main \"main\" %1");
}

TEST_F(SpirvWriterTest, Spv14_CopyLogical) {
    auto* ssbo = b.Var("ssbo", core::AddressSpace::kStorage, ty.array(ty.u32(), 4),
                       core::Access::kReadWrite);
    mod.root_block->Append(ssbo);
    ssbo->SetBindingPoint(0, 0);
    auto* wg = b.Var("wg", core::AddressSpace::kWorkgroup, ty.array(ty.u32(), 4),
                     core::Access::kReadWrite);
    mod.root_block->Append(wg);
    auto* func = b.ComputeFunction("main");
    b.Append(func->Block(), [&] {  //
        auto* load = b.Load(ssbo);
        b.Store(wg, load);
        b.Return(func);
    });

    Options options;
    options.remapped_entry_point_name = "";
    options.spirv_version = SpvVersion::kSpv14;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
               ; Annotations
               OpDecorate %_arr_uint_uint_4 ArrayStride 4
               OpMemberDecorate %ssbo_block_tint_explicit_layout 0 Offset 0
               OpDecorate %ssbo_block_tint_explicit_layout Block
               OpDecorate %1 DescriptorSet 0
               OpDecorate %1 Binding 0
               OpDecorate %1 Coherent
)");
    EXPECT_INST(R"(
               ; Types, variables and constants
       %uint = OpTypeInt 32 0
     %uint_4 = OpConstant %uint 4
%_arr_uint_uint_4 = OpTypeArray %uint %uint_4       ; ArrayStride 4
%ssbo_block_tint_explicit_layout = OpTypeStruct %_arr_uint_uint_4   ; Block
%_ptr_StorageBuffer_ssbo_block_tint_explicit_layout = OpTypePointer StorageBuffer %ssbo_block_tint_explicit_layout
          %1 = OpVariable %_ptr_StorageBuffer_ssbo_block_tint_explicit_layout StorageBuffer     ; DescriptorSet 0, Binding 0, Coherent
%_arr_uint_uint_4_0 = OpTypeArray %uint %uint_4
%_ptr_Workgroup__arr_uint_uint_4_0 = OpTypePointer Workgroup %_arr_uint_uint_4_0
         %wg = OpVariable %_ptr_Workgroup__arr_uint_uint_4_0 Workgroup
)");
    EXPECT_INST(R"(
         %25 = OpAccessChain %_ptr_StorageBuffer__arr_uint_uint_4 %1 %uint_0
         %28 = OpLoad %_arr_uint_uint_4 %25 None
         %29 = OpCopyLogical %_arr_uint_uint_4_0 %28
               OpStore %wg %29 None
               OpReturn
)");
}

TEST_F(SpirvWriterTest, StripAllNames) {
    auto* str = ty.Struct(mod.symbols.New("MyStruct"), {
                                                           {mod.symbols.Register("a"), ty.i32()},
                                                           {mod.symbols.Register("b"), ty.vec4i()},
                                                       });
    auto* func = b.ComputeFunction("main");
    auto* idx = b.FunctionParam("idx", ty.u32());
    idx->SetBuiltin(core::BuiltinValue::kLocalInvocationIndex);
    func->AppendParam(idx);
    b.Append(func->Block(), [&] {  //
        auto* var = b.Var("str", ty.ptr<function>(str));
        auto* val = b.Load(var);
        mod.SetName(val, "val");
        auto* a = b.Access<i32>(val, 0_u);
        mod.SetName(a, "a");
        b.Return(func);
    });

    Options options;
    options.strip_all_names = true;
    options.remapped_entry_point_name = "tint_entry_point";
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
               OpEntryPoint GLCompute %16 "tint_entry_point" %gl_LocalInvocationIndex
               OpExecutionMode %16 LocalSize 1 1 1

               ; Annotations
               OpDecorate %gl_LocalInvocationIndex BuiltIn LocalInvocationIndex

               ; Types, variables and constants
       %uint = OpTypeInt 32 0
%_ptr_Input_uint = OpTypePointer Input %uint
%gl_LocalInvocationIndex = OpVariable %_ptr_Input_uint Input    ; BuiltIn LocalInvocationIndex
       %void = OpTypeVoid
          %7 = OpTypeFunction %void %uint
        %int = OpTypeInt 32 1
      %v4int = OpTypeVector %int 4
 %_struct_11 = OpTypeStruct %int %v4int
%_ptr_Function__struct_11 = OpTypePointer Function %_struct_11
         %14 = OpConstantNull %_struct_11
         %17 = OpTypeFunction %void

               ; Function 4
          %4 = OpFunction %void None %7
          %6 = OpFunctionParameter %uint
          %8 = OpLabel
          %9 = OpVariable %_ptr_Function__struct_11 Function %14
         %15 = OpLoad %_struct_11 %9 None
               OpReturn
               OpFunctionEnd

               ; Function 16
         %16 = OpFunction %void None %17
         %18 = OpLabel
         %19 = OpLoad %uint %gl_LocalInvocationIndex None
         %20 = OpFunctionCall %void %4 %19
               OpReturn
               OpFunctionEnd
)");
}

TEST_F(SpirvWriterTest, WorkgroupStorageSize_OverflowAfterAlign) {
    auto* var = mod.root_block->Append(b.Var<workgroup, array<u32, 0x3FFFFFFFu>>("a"));
    auto* foo = b.ComputeFunction("main", 64_u, 1_u, 1_u);
    b.Append(foo->Block(), [&] {  //
        b.Load(b.Access<ptr<workgroup, u32>>(var, 0_u));
        b.Return(foo);
    });

    auto result = Generate();
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_EQ(workgroup_info.storage_size, 0x100000000ull);
}

TEST_F(SpirvWriterTest, CanGenerate_StructMemberPadding_TooLarge) {
    ty.Get<core::type::Struct>(
        mod.symbols.New("S"),
        tint::Vector{ty.Get<core::type::StructMember>(mod.symbols.New("a"), ty.i32(), 0u, 0u, 4u,
                                                      4u, core::IOAttributes{}),
                     ty.Get<core::type::StructMember>(
                         mod.symbols.New("b"), ty.i32(), 1u,
                         static_cast<uint32_t>(tint::internal_limits::kMaxStructMemberPadding + 4),
                         4u, 4u, core::IOAttributes{})},
        8u /* size */);

    auto* ep = b.ComputeFunction("main");
    b.Append(ep->Block(), [&] { b.Return(ep); });

    Options options;
    auto result = Generate(options);
    ASSERT_NE(result, Success);
    EXPECT_THAT(result.Failure().reason, testing::HasSubstr("is larger than the maximum"));
}

TEST_F(SpirvWriterTest, PolyfillPixelCenter) {
    auto* position = b.FunctionParam("position", ty.vec4f());
    position->SetBuiltin(core::BuiltinValue::kPosition);

    auto* ep = b.FragmentFunction("main", ty.void_());
    ep->SetParams({position});

    b.Append(ep->Block(), [&] {
        b.Let("p", position);
        b.Return(ep);
    });

    Options options;
    options.polyfill_pixel_center = 0;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
       %main = OpFunction %void None %12
         %13 = OpLabel
         %14 = OpLoad %v4float %main_position_Input None
         %15 = OpVectorShuffle %v2float %14 %14 0 1
         %17 = OpExtInst %v2float %18 Floor %15
         %19 = OpFAdd %v2float %17 %20
         %22 = OpExtInst %v4float %18 InterpolateAtOffset %main_loc0_Input %23
         %24 = OpCompositeExtract %float %22 2
         %25 = OpCompositeExtract %float %22 3
         %26 = OpFDiv %float %24 %25
         %27 = OpFDiv %float %float_1 %25
         %29 = OpCompositeConstruct %v4float %19 %26 %27
         %30 = OpFunctionCall %void %main_inner %29
               OpReturn
               OpFunctionEnd
)");
}

TEST_F(SpirvWriterTest, MaximalReconvergence_Compute) {
    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    ep->Block()->Append(b.Return(ep));

    Options options;
    options.extensions.use_maximal_reconvergence = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
               OpExtension "SPV_KHR_maximal_reconvergence"
               OpMemoryModel Logical GLSL450
               OpEntryPoint GLCompute %main "main"
               OpExecutionMode %main LocalSize 1 1 1
               OpExecutionMode %main MaximallyReconvergesKHR
)");
}

TEST_F(SpirvWriterTest, MaximalReconvergence_Fragment) {
    auto* ep = b.FragmentFunction("main", ty.void_());
    ep->Block()->Append(b.Return(ep));

    Options options;
    options.extensions.use_maximal_reconvergence = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
               OpExtension "SPV_KHR_maximal_reconvergence"
               OpMemoryModel Logical GLSL450
               OpEntryPoint Fragment %main "main"
               OpExecutionMode %main OriginUpperLeft
               OpExecutionMode %main MaximallyReconvergesKHR
)");
}

TEST_F(SpirvWriterTest, MaximalReconvergence_Vertex) {
    auto* ep = b.Function("main", ty.vec4f(), core::ir::Function::PipelineStage::kVertex);
    ep->SetReturnAttributes({.builtin = core::BuiltinValue::kPosition});
    ep->Block()->Append(b.Return(ep, b.Zero(ty.vec4f())));

    Options options;
    options.extensions.use_maximal_reconvergence = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
               OpExtension "SPV_KHR_maximal_reconvergence"
               OpMemoryModel Logical GLSL450
               OpEntryPoint Vertex %main "main" %main_position_Output %main___point_size_Output
               OpExecutionMode %main MaximallyReconvergesKHR
)");
}

TEST_F(SpirvWriterTest, SubgroupUniformControlFlow_Compute) {
    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    ep->Block()->Append(b.Return(ep));

    Options options;
    options.extensions.use_subgroup_uniform_control_flow = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
               OpExtension "SPV_KHR_subgroup_uniform_control_flow"
               OpMemoryModel Logical GLSL450
               OpEntryPoint GLCompute %main "main"
               OpExecutionMode %main LocalSize 1 1 1
               OpExecutionMode %main SubgroupUniformControlFlowKHR
)");
}

TEST_F(SpirvWriterTest, SubgroupUniformControlFlow_Fragment) {
    auto* ep = b.FragmentFunction("main", ty.void_());
    ep->Block()->Append(b.Return(ep));

    Options options;
    options.extensions.use_subgroup_uniform_control_flow = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(
               OpExtension "SPV_KHR_subgroup_uniform_control_flow"
               OpMemoryModel Logical GLSL450
               OpEntryPoint Fragment %main "main"
               OpExecutionMode %main OriginUpperLeft
               OpExecutionMode %main SubgroupUniformControlFlowKHR
)");
}

TEST_F(SpirvWriterTest, SubgroupUniformControlFlow_Vertex) {
    auto* ep = b.Function("main", ty.vec4f(), core::ir::Function::PipelineStage::kVertex);
    ep->SetReturnAttributes({.builtin = core::BuiltinValue::kPosition});
    ep->Block()->Append(b.Return(ep, b.Zero(ty.vec4f())));

    Options options;
    options.extensions.use_subgroup_uniform_control_flow = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(
        R"(              OpCapability Shader
               OpMemoryModel Logical GLSL450
               OpEntryPoint Vertex %main "main" %main_position_Output %main___point_size_Output

)");
}

TEST_F(SpirvWriterTest, BufferView_Vec2h_Via_U16) {
    mod.properties.Add(core::ir::Property::kAllowBufferTypes);
    auto* v = b.Var("v", ty.ptr(storage, ty.unsized_buffer()));
    v->SetBindingPoint(0, 0);
    mod.root_block->Append(v);

    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    b.Append(ep->Block(), [&] {
        auto* view = b.CallExplicit(ty.ptr(storage, ty.vec2h()), core::BuiltinFn::kBufferView,
                                    Vector<core::ir::TemplateParameter, 1>{ty.vec2h()}, v, 0_u);
        b.Store(view, b.Zero(ty.vec2h()));
        b.Return(ep);
    });

    Options options;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST(R"(OpCapability Int16)");
    EXPECT_INST(R"(OpTypeInt 16 0)");
}

TEST_F(SpirvWriterTest, Alignment_Load_Workgroup) {
    auto* v = b.Var("v", ty.ptr(workgroup, ty.u32()));
    mod.root_block->Append(v);

    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    b.Append(ep->Block(), [&] {
        auto* ld = b.Load(v);
        ld->SetAlignment(16);
        b.Return(ep);
    });

    Options options;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpLoad %uint %v None");
}

TEST_F(SpirvWriterTest, Alignment_Load) {
    auto* v = b.Var("v", ty.ptr(storage, ty.u32()));
    v->SetBindingPoint(0, 0);
    mod.root_block->Append(v);

    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    b.Append(ep->Block(), [&] {
        auto* ld = b.Load(v);
        ld->SetAlignment(16);
        b.Return(ep);
    });

    Options options;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpLoad %uint %9 Aligned 16");
}

TEST_F(SpirvWriterTest, Alignment_LoadVectorElement) {
    auto* v = b.Var("v", ty.ptr(storage, ty.vec4u()));
    v->SetBindingPoint(0, 0);
    mod.root_block->Append(v);

    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    b.Append(ep->Block(), [&] {
        auto* ld = b.LoadVectorElement(v, 2_u);
        ld->SetAlignment(8);
        b.Return(ep);
    });

    Options options;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpLoad %uint %13 Aligned 8");
}

TEST_F(SpirvWriterTest, Alignment_Store) {
    auto* v = b.Var("v", ty.ptr(storage, ty.u32()));
    v->SetBindingPoint(0, 0);
    mod.root_block->Append(v);

    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    b.Append(ep->Block(), [&] {
        auto* st = b.Store(v, 0_u);
        st->SetAlignment(16);
        b.Return(ep);
    });

    Options options;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpStore %9 %uint_0 Aligned 16");
}

TEST_F(SpirvWriterTest, Alignment_StoreVectorElement) {
    auto* v = b.Var("v", ty.ptr(storage, ty.vec4u()));
    v->SetBindingPoint(0, 0);
    mod.root_block->Append(v);

    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    b.Append(ep->Block(), [&] {
        auto* st = b.StoreVectorElement(v, 2_u, 0_u);
        st->SetAlignment(8);
        b.Return(ep);
    });

    Options options;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpStore %13 %uint_0 Aligned 8");
}

TEST_F(SpirvWriterTest, Alignment_CooperativeMatrixLoad) {
    auto* mat_ty = ty.subgroup_matrix(core::SubgroupMatrixKind::kLeft, ty.f32(), 8, 8);
    auto* v = b.Var("v", ty.ptr(storage, ty.runtime_array(ty.f32())));
    v->SetBindingPoint(0, 0);
    mod.root_block->Append(v);

    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    b.Append(ep->Block(), [&] {
        auto* ld = b.CallExplicit(
            mat_ty, core::BuiltinFn::kSubgroupMatrixLoad,
            Vector<core::ir::TemplateParameter, 2>{mat_ty, core::Majorness::kRowMajor}, v, 0_u,
            8_u);
        ld->AsInstruction()->SetAlignment(64);
        b.Return(ep);
    });

    Options options;
    options.extensions.use_vulkan_memory_model = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpCooperativeMatrixLoadKHR %25 %22 %uint_0 %19 Aligned|NonPrivatePointer 64");
}

TEST_F(SpirvWriterTest, Alignment_CooperativeMatrixStore) {
    auto* mat_ty = ty.subgroup_matrix(core::SubgroupMatrixKind::kLeft, ty.f32(), 8, 8);
    auto* v = b.Var("v", ty.ptr(storage, ty.runtime_array(ty.f32())));
    v->SetBindingPoint(0, 0);
    mod.root_block->Append(v);

    auto* ep = b.ComputeFunction("main", 1_u, 1_u, 1_u);
    b.Append(ep->Block(), [&] {
        auto* m = b.Construct(mat_ty);
        auto* st = b.CallExplicit(
            ty.void_(), core::BuiltinFn::kSubgroupMatrixStore,
            Vector<core::ir::TemplateParameter, 1>{core::Majorness::kRowMajor}, v, 0_u, m, 8_u);
        st->AsInstruction()->SetAlignment(64);
        b.Return(ep);
    });

    Options options;
    options.extensions.use_vulkan_memory_model = true;
    auto result = Generate(options);
    ASSERT_EQ(result, Success) << result.Failure() << output_;
    EXPECT_INST("OpCooperativeMatrixStoreKHR %25 %10 %uint_0 %23 Aligned|NonPrivatePointer 64");
}

}  // namespace
}  // namespace tint::spirv::writer
