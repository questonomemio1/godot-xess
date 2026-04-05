#include "rcas.h"

#include "servers/rendering/renderer_rd/storage_rd/material_storage.h"
#include "servers/rendering/renderer_rd/uniform_set_cache_rd.h"

using namespace RendererRD;

namespace {
enum {
	RCAS_UPSCALE_PASS_RCAS = 1
};
}

RCAS::RCAS() {
	Vector<String> modes;
	modes.push_back("\n#define MODE_FSR_UPSCALE_NORMAL\n");
	modes.push_back("\n#define MODE_FSR_UPSCALE_FALLBACK\n");
	shader.initialize(modes);

	RCASShaderVariant variant;
	if (RD::get_singleton()->has_feature(RD::SUPPORTS_HALF_FLOAT)) {
		variant = RCAS_SHADER_VARIANT_NORMAL;
	} else {
		variant = RCAS_SHADER_VARIANT_FALLBACK;
	}

	shader_version = shader.version_create();
	pipeline.create_compute_pipeline(shader.version_get_shader(shader_version, variant));
}

RCAS::~RCAS() {
	pipeline.free();
	shader.version_free(shader_version);
}

void RCAS::process(Ref<RenderSceneBuffersRD> p_render_buffers, RID p_source_rd_texture, RID p_destination_texture, float p_sharpness) {
	UniformSetCacheRD *uniform_set_cache = UniformSetCacheRD::get_singleton();
	ERR_FAIL_NULL(uniform_set_cache);
	MaterialStorage *material_storage = MaterialStorage::get_singleton();
	ERR_FAIL_NULL(material_storage);

	Size2i target_size = p_render_buffers->get_target_size();

	RCASPushConstant push_constant;
	memset(&push_constant, 0, sizeof(RCASPushConstant));

	const int dispatch_x = (target_size.x + 15) / 16;
	const int dispatch_y = (target_size.y + 15) / 16;

	RD::ComputeListID compute_list = RD::get_singleton()->compute_list_begin();
	RD::get_singleton()->compute_list_bind_compute_pipeline(compute_list, pipeline.get_rid());

	push_constant.resolution_width = target_size.width;
	push_constant.resolution_height = target_size.height;
	push_constant.upscaled_width = target_size.width;
	push_constant.upscaled_height = target_size.height;
	push_constant.sharpness = p_sharpness;
	push_constant.pass = RCAS_UPSCALE_PASS_RCAS;

	RID shader_rid = shader.version_get_shader(shader_version, 0);
	ERR_FAIL_COND(shader_rid.is_null());

	RID default_sampler = material_storage->sampler_rd_get_default(RSE::CANVAS_ITEM_TEXTURE_FILTER_LINEAR, RSE::CANVAS_ITEM_TEXTURE_REPEAT_DISABLED);
	RD::Uniform u_source_rd_texture(RD::UNIFORM_TYPE_SAMPLER_WITH_TEXTURE, 0, { default_sampler, p_source_rd_texture });
	RD::Uniform u_destination_texture(RD::UNIFORM_TYPE_IMAGE, 0, { p_destination_texture });

	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader_rid, 0, u_source_rd_texture), 0);
	RD::get_singleton()->compute_list_bind_uniform_set(compute_list, uniform_set_cache->get_cache(shader_rid, 1, u_destination_texture), 1);
	RD::get_singleton()->compute_list_set_push_constant(compute_list, &push_constant, sizeof(RCASPushConstant));
	RD::get_singleton()->compute_list_dispatch(compute_list, dispatch_x, dispatch_y, 1);
	RD::get_singleton()->compute_list_end();
}
