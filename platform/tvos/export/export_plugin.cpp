/**************************************************************************/
/*  export_plugin.cpp                                                     */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "export_plugin.h"

#include "logo_svg.gen.h"
#include "run_icon_svg.gen.h"

#include "editor/editor_node.h"
#include "main/splash.gen.h"

Vector<String> EditorExportPlatformTVOS::device_types({ "appleTV" });

void EditorExportPlatformTVOS::initialize() {
	if (EditorNode::get_singleton()) {
		EditorExportPlatformAppleEmbedded::_initialize(_tvos_logo_svg, _tvos_run_icon_svg);
#ifdef MACOS_ENABLED
		_start_remote_device_poller_thread();
#endif
	}
}

EditorExportPlatformTVOS::~EditorExportPlatformTVOS() {
#ifdef MACOS_ENABLED
	_stop_remote_device_poller_thread();
#endif
}

void EditorExportPlatformTVOS::get_export_options(List<ExportOption> *r_options) const {
	EditorExportPlatformAppleEmbedded::get_export_options(r_options);

	r_options->push_back(ExportOption(PropertyInfo(Variant::STRING, "application/min_tvos_version"), get_minimum_deployment_target()));
}

bool EditorExportPlatformTVOS::get_export_option_visibility(const EditorExportPreset *p_preset, const String &p_option) const {
	// tvOS has no tinted app icons, so hide the inherited tinted icon options.
	if (p_option.begins_with("icons/") && p_option.ends_with("_tinted")) {
		return false;
	}
	// These iOS device requirements do not apply to tvOS and are rejected by
	// App Store validation, so they are not exposed here.
	if (p_option == "capabilities/performance_a12" || p_option == "capabilities/performance_gaming_tier" || p_option == "capabilities/access_wifi") {
		return false;
	}
	return EditorExportPlatformAppleEmbedded::get_export_option_visibility(p_preset, p_option);
}

bool EditorExportPlatformTVOS::has_valid_export_configuration(const Ref<EditorExportPreset> &p_preset, String &r_error, bool &r_missing_templates, bool p_debug) const {
	bool valid = EditorExportPlatformAppleEmbedded::has_valid_export_configuration(p_preset, r_error, r_missing_templates, p_debug);

	String err;
	String rendering_method = get_project_setting(p_preset, "rendering/renderer/rendering_method.mobile");
	String rendering_driver = get_project_setting(p_preset, "rendering/rendering_device/driver." + get_platform_name());
	if ((rendering_method == "forward_plus" || rendering_method == "mobile") && rendering_driver == "metal") {
		float version = p_preset->get("application/min_tvos_version").operator String().to_float();
		if (version < 14.0) {
			err += TTR("Metal renderer require tvOS 14+.") + "\n";
		}
	}

	if (!err.is_empty()) {
		if (!r_error.is_empty()) {
			r_error += err;
		} else {
			r_error = err;
		}
	}

	return valid;
}

HashMap<String, Variant> EditorExportPlatformTVOS::get_custom_project_settings(const Ref<EditorExportPreset> &p_preset) const {
	return HashMap<String, Variant>();
}

Error EditorExportPlatformTVOS::_export_loading_screen_file(const Ref<EditorExportPreset> &p_preset, const String &p_dest_dir) {
	return OK;
}

Vector<EditorExportPlatformAppleEmbedded::IconInfo> EditorExportPlatformTVOS::get_icon_infos() const {
	return {
		// tvOS App Icons (flat, v1)
		{ PNAME("icons/tvos_small_app_icon"), "tv", "AppIcon-400x240", "400", "1x", "400x240", true },
		{ PNAME("icons/tvos_large_app_icon"), "tv", "AppIcon-1280x768", "1280", "1x", "1280x768", true },
		{ PNAME("icons/tvos_top_shelf"), "tv", "TopShelf-1920x720", "1920", "1x", "1920x720", false },
		{ PNAME("icons/tvos_top_shelf_wide"), "tv", "TopShelfWide-2320x720", "2320", "1x", "2320x720", false },
	};
}

Error EditorExportPlatformTVOS::_export_icons(const Ref<EditorExportPreset> &p_preset, const String &p_iconset_dir) {
	// tvOS does not use a flat .appiconset like iOS. It requires a Brand Assets
	// catalog containing layered image stacks for the app icons and image sets
	// for the Top Shelf. Anything else compiles to an empty icon. Build it under
	// Images.xcassets/AppIcon.brandassets so the ASSETCATALOG_COMPILER_APPICON_NAME
	// build setting ("AppIcon") resolves to it, and remove the iOS-style
	// appiconset the base class created for us.
	const String info_blob = "\"info\":{\"author\":\"xcode\",\"version\":1}";

	String iconset_dir = p_iconset_dir.trim_suffix("/");
	String brand_dir = iconset_dir.get_base_dir().path_join("AppIcon.brandassets");

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (da.is_null()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), TTR("Could not access the filesystem."));
		return ERR_CANT_CREATE;
	}

	// The shared exporter created an empty AppIcon.appiconset for us. tvOS does
	// not use it and it would collide with the AppIcon brand asset, so drop it.
	if (da->dir_exists(iconset_dir)) {
		da->remove(iconset_dir);
	}

	Color boot_bg_color = get_project_setting(p_preset, "application/boot_splash/bg_color");
	int interpolation = p_preset->get("application/icon_interpolation").operator int();

	auto write_json = [&](const String &p_path, const String &p_content) -> Error {
		Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
		if (f.is_null()) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat(TTR("Could not write to a file at path \"%s\"."), p_path));
			return ERR_CANT_CREATE;
		}
		f->store_string(p_content);
		return OK;
	};

	auto make_dir = [&](const String &p_dir) -> Error {
		Error e = da->make_dir_recursive(p_dir);
		if (e != OK && e != ERR_ALREADY_EXISTS) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat(TTR("Could not create a directory at path \"%s\"."), p_dir));
			return e;
		}
		return OK;
	};

	auto save_icon = [&](const String &p_key, const String &p_icon_path, int p_width, int p_height, bool p_force_opaque, bool p_resize_warning, const String &p_out_png) -> Error {
		Error e = OK;
		Ref<Image> img = _load_icon_or_splash_image(p_icon_path, &e);
		if (e != OK || img.is_null() || img->is_empty()) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat("Invalid icon (%s): '%s'.", p_key, p_icon_path));
			return ERR_UNCONFIGURED;
		}
		if (p_force_opaque && img->detect_alpha() != Image::ALPHA_NONE) {
			if (p_resize_warning) {
				add_message(EXPORT_MESSAGE_WARNING, TTR("Export Icons"), vformat("Icon (%s) must be opaque.", p_key));
			}
			img->resize(p_width, p_height, (Image::Interpolation)interpolation);
			Ref<Image> new_img = Image::create_empty(p_width, p_height, false, Image::FORMAT_RGBA8);
			new_img->fill(boot_bg_color);
			_blend_and_rotate(new_img, img, false);
			e = new_img->save_png(p_out_png);
		} else {
			if (img->get_width() != p_width || img->get_height() != p_height) {
				if (p_resize_warning) {
					add_message(EXPORT_MESSAGE_WARNING, TTR("Export Icons"), vformat("Icon (%s): '%s' has incorrect size %s and was automatically resized to %s.", p_key, p_icon_path, img->get_size(), Vector2i(p_width, p_height)));
				}
				img->resize(p_width, p_height, (Image::Interpolation)interpolation);
			}
			e = img->save_png(p_out_png);
		}
		if (e != OK) {
			add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat("Failed to export icon (%s): '%s'.", p_key, p_icon_path));
		}
		return e;
	};

	// Builds an image set, emitting the @1x and (when p_hidpi) @2x scales tvOS
	// expects, plus the dark appearance variant when the matching export option
	// is set (mirroring the iOS exporter) so the exposed options are not silently
	// ignored. tvOS has no tinted app icons, so that appearance, which the iOS
	// exporter does support, is intentionally not emitted here.
	auto build_imageset = [&](const String &p_dir, const String &p_preset_key, const String &p_png_base, int p_width, int p_height, bool p_hidpi, bool p_force_opaque) -> Error {
		Error e = make_dir(p_dir);
		if (e != OK) {
			return e;
		}

		const char *appearance_suffix[] = { "", "_dark" };
		const char *appearance_value[] = { nullptr, "dark" };
		const int scale_count = p_hidpi ? 2 : 1;

		String images_json;
		for (int scale = 1; scale <= scale_count; scale++) {
			String scale_str = itos(scale) + "x";
			for (uint64_t mode = 0; mode < std_size(appearance_suffix); mode++) {
				String suffix = appearance_suffix[mode];
				String icon_path = p_preset->get(p_preset_key + suffix);
				bool resize_warning = true;
				if (icon_path.is_empty()) {
					// Fall back to the generic 1024x1024 icon of the same appearance.
					icon_path = p_preset->get("icons/icon_1024x1024" + suffix);
					resize_warning = false;
				}
				if (icon_path.is_empty()) {
					// Only the default appearance falls back to the main app icon; a
					// missing dark variant is simply not emitted.
					if (mode != 0) {
						continue;
					}
					icon_path = get_project_setting(p_preset, "application/config/icon");
					resize_warning = false;
				}

				String png_name = p_png_base + suffix + "@" + scale_str + ".png";
				e = save_icon(p_preset_key + suffix, icon_path, p_width * scale, p_height * scale, p_force_opaque, resize_warning, p_dir.path_join(png_name));
				if (e != OK) {
					return e;
				}

				if (!images_json.is_empty()) {
					images_json += ",";
				}
				images_json += "{";
				if (appearance_value[mode]) {
					images_json += vformat("\"appearances\":[{\"appearance\":\"luminosity\",\"value\":\"%s\"}],", appearance_value[mode]);
				}
				images_json += vformat("\"filename\":\"%s\",\"idiom\":\"tv\",\"scale\":\"%s\"}", png_name, scale_str);
			}
		}

		return write_json(p_dir.path_join("Contents.json"), "{\"images\":[" + images_json + "]," + info_blob + "}");
	};

	// Fills an image set with fully transparent images matching p_dir's scales,
	// used for the front layer of an app icon image stack.
	auto build_transparent_imageset = [&](const String &p_dir, int p_width, int p_height, bool p_hidpi) -> Error {
		Error e = make_dir(p_dir);
		if (e != OK) {
			return e;
		}

		String images_json;
		for (int scale = 1; scale <= (p_hidpi ? 2 : 1); scale++) {
			String scale_str = itos(scale) + "x";
			String png_name = "Front@" + scale_str + ".png";
			Ref<Image> transparent = Image::create_empty(p_width * scale, p_height * scale, false, Image::FORMAT_RGBA8);
			transparent->fill(Color(0, 0, 0, 0));
			e = transparent->save_png(p_dir.path_join(png_name));
			if (e != OK) {
				add_message(EXPORT_MESSAGE_ERROR, TTR("Export Icons"), vformat(TTR("Could not write to a file at path \"%s\"."), p_dir.path_join(png_name)));
				return e;
			}
			if (!images_json.is_empty()) {
				images_json += ",";
			}
			images_json += vformat("{\"filename\":\"%s\",\"idiom\":\"tv\",\"scale\":\"%s\"}", png_name, scale_str);
		}

		return write_json(p_dir.path_join("Contents.json"), "{\"images\":[" + images_json + "]," + info_blob + "}");
	};

	struct BrandAsset {
		const char *preset_key;
		const char *png_base;
		const char *dir_name;
		const char *role;
		const char *size;
		int width;
		int height;
		bool hidpi;
		bool is_stack;
		bool force_opaque;
	};

	// The App Store app icon (1280x768) is @1x only; every other asset also needs
	// an @2x variant.
	const BrandAsset assets[] = {
		{ "icons/tvos_small_app_icon", "AppIcon-400x240", "App Icon.imagestack", "primary-app-icon", "400x240", 400, 240, true, true, true },
		{ "icons/tvos_large_app_icon", "AppIcon-1280x768", "App Icon - App Store.imagestack", "primary-app-icon", "1280x768", 1280, 768, false, true, true },
		{ "icons/tvos_top_shelf", "TopShelf-1920x720", "Top Shelf Image.imageset", "top-shelf-image", "1920x720", 1920, 720, true, false, false },
		{ "icons/tvos_top_shelf_wide", "TopShelfWide-2320x720", "Top Shelf Image Wide.imageset", "top-shelf-image-wide", "2320x720", 2320, 720, true, false, false },
	};

	String brand_json = "{\"assets\":[";
	for (uint64_t i = 0; i < std_size(assets); ++i) {
		const BrandAsset &a = assets[i];

		if (i > 0) {
			brand_json += ",";
		}
		brand_json += vformat("{\"filename\":\"%s\",\"idiom\":\"tv\",\"role\":\"%s\",\"size\":\"%s\"}", a.dir_name, a.role, a.size);

		if (!a.is_stack) {
			// Top Shelf images are plain image sets.
			Error e = build_imageset(brand_dir.path_join(a.dir_name), a.preset_key, a.png_base, a.width, a.height, a.hidpi, a.force_opaque);
			if (e != OK) {
				return e;
			}
			continue;
		}

		// App icons must be layered image stacks with at least two layers. The
		// icon goes on the back layer with a transparent front layer on top; the
		// appearance variants live in the back layer's image set. Users who want a
		// parallax effect can add more layers to the generated stack in Xcode.
		String stack_dir = brand_dir.path_join(a.dir_name);
		String back_layer = stack_dir.path_join("Back.imagestacklayer");
		String front_layer = stack_dir.path_join("Front.imagestacklayer");

		Error e = build_imageset(back_layer.path_join("Content.imageset"), a.preset_key, a.png_base, a.width, a.height, a.hidpi, a.force_opaque);
		if (e != OK) {
			return e;
		}
		e = write_json(back_layer.path_join("Contents.json"), "{" + info_blob + "}");
		if (e != OK) {
			return e;
		}

		e = build_transparent_imageset(front_layer.path_join("Content.imageset"), a.width, a.height, a.hidpi);
		if (e != OK) {
			return e;
		}
		e = write_json(front_layer.path_join("Contents.json"), "{" + info_blob + "}");
		if (e != OK) {
			return e;
		}
		e = write_json(stack_dir.path_join("Contents.json"), "{\"layers\":[{\"filename\":\"Front.imagestacklayer\"},{\"filename\":\"Back.imagestacklayer\"}]," + info_blob + "}");
		if (e != OK) {
			return e;
		}
	}
	brand_json += "]," + info_blob + "}";

	return write_json(brand_dir.path_join("Contents.json"), brand_json);
}

String EditorExportPlatformTVOS::_process_config_file_line(const Ref<EditorExportPreset> &p_preset, const String &p_line, const AppleEmbeddedConfigData &p_config, bool p_debug, const CodeSigningDetails &p_code_signing) {
	// Do tvOS specific processing first, and call super implementation if there are no matches

	String strnew;

	// Supported Destinations
	if (p_line.contains("$targeted_device_family")) {
		strnew += p_line.replace("$targeted_device_family", "3") + "\n";

		// MoltenVK Framework not used on tvOS
	} else if (p_line.contains("$moltenvk_buildfile")) {
		strnew += p_line.replace("$moltenvk_buildfile", "") + "\n";
	} else if (p_line.contains("$moltenvk_fileref")) {
		strnew += p_line.replace("$moltenvk_fileref", "") + "\n";
	} else if (p_line.contains("$moltenvk_buildphase")) {
		strnew += p_line.replace("$moltenvk_buildphase", "") + "\n";
	} else if (p_line.contains("$moltenvk_buildgrp")) {
		strnew += p_line.replace("$moltenvk_buildgrp", "") + "\n";

		// Launch Storyboard (not used on tvOS)
	} else if (p_line.contains("$plist_launch_screen_name")) {
		strnew += p_line.replace("$plist_launch_screen_name", "") + "\n";
	} else if (p_line.contains("$pbx_launch_screen_file_reference")) {
		strnew += p_line.replace("$pbx_launch_screen_file_reference", "") + "\n";
	} else if (p_line.contains("$pbx_launch_screen_copy_files")) {
		strnew += p_line.replace("$pbx_launch_screen_copy_files", "") + "\n";
	} else if (p_line.contains("$pbx_launch_screen_build_phase")) {
		strnew += p_line.replace("$pbx_launch_screen_build_phase", "") + "\n";
	} else if (p_line.contains("$pbx_launch_screen_build_reference")) {
		strnew += p_line.replace("$pbx_launch_screen_build_reference", "") + "\n";
	} else if (p_line.contains("$launch_screen_image_mode")) {
		strnew += p_line.replace("$launch_screen_image_mode", "") + "\n";
	} else if (p_line.contains("$launch_screen_background_color")) {
		strnew += p_line.replace("$launch_screen_background_color", "") + "\n";

		// Required Device Capabilities. The iOS values the shared exporter adds
		// (iphone-ipad-minimum-performance-a12, and wifi, which Apple TV may reach
		// the network over Ethernet instead of) are rejected by App Store
		// validation on tvOS, so only plugin and user-supplied capabilities are
		// emitted here.
	} else if (p_line.contains("$required_device_capabilities")) {
		String capabilities;
		for (const String &capability : p_config.capabilities) {
			capabilities += "<string>" + capability + "</string>\n";
		}
		for (const String &cap : p_preset->get("capabilities/additional").operator PackedStringArray()) {
			capabilities += "<string>" + cap + "</string>\n";
		}
		strnew += p_line.replace("$required_device_capabilities", capabilities);

		// OS Deployment Target
	} else if (p_line.contains("$os_deployment_target")) {
		String min_version = p_preset->get("application/min_" + get_platform_name() + "_version");
		String value = "TVOS_DEPLOYMENT_TARGET = " + min_version + ";";
		strnew += p_line.replace("$os_deployment_target", value) + "\n";

		// Valid Archs
	} else if (p_line.contains("$valid_archs")) {
		strnew += p_line.replace("$valid_archs", "arm64 x86_64") + "\n";

		// Application Scene Manifest - Default Session Role
	} else if (p_line.contains("$application_scene_manifest_default_session_role")) {
		strnew += p_line.replace("$application_scene_manifest_default_session_role", "") + "\n";

		// Application Scene Manifest - Immersive Configuration
	} else if (p_line.contains("$application_scene_manifest_immersive_configuration")) {
		strnew += p_line.replace("$application_scene_manifest_immersive_configuration", "") + "\n";

		// Apple Embedded common
	} else {
		strnew += EditorExportPlatformAppleEmbedded::_process_config_file_line(p_preset, p_line, p_config, p_debug, p_code_signing);
	}

	return strnew;
}
