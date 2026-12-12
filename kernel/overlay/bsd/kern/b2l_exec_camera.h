/* SPDX-License-Identifier: BSD-2-Clause */
/* B1L-0519: cameracaptured gets b2l-cam.dylib (userland/camera27: Scion's cam.dylib), which hands iOS's capture stack a
 * camera device reading /dev/hakios-camera; its back stream also carries the flashlight (TorchLevel to
 * /dev/hakios-torch). Included by b2l_exec_graphics_diag.h after b2l_exec_bluetooth.h. Kill switch: b2l_cam_ios=0. */
#ifndef B2L_EXEC_CAMERA_H
#define B2L_EXEC_CAMERA_H

#define B2L_CAM_PATH "/usr/libexec/cameracaptured"
#define B2L_CAM_LIB  "/usr/local/lib/b2l-cam.dylib"
int b2l_cam_dyld_pid = -1;

static int
b2l_exec_cam(struct image_params *imgp, int pointer_size)
{
	int enabled = 1;
	PE_parse_boot_argn("b2l_cam_ios", &enabled, sizeof(enabled));
	if (!enabled || (pointer_size != 4 && pointer_size != 8)) return 0;
	const char *path = imgp->ip_strings + strlen(EXECUTABLE_KEY);
	if (strcmp(path, B2L_CAM_PATH)) return 0;
	vnode_t lib = NULLVP;
	if (vnode_lookup(B2L_CAM_LIB, 0, &lib, vfs_context_kernel())) {
		printf("B2L CAMERA EXEC: %s missing, %s left alone\n", B2L_CAM_LIB, path);
		return 0;
	}
	vnode_put(lib);
	b2l_cam_dyld_pid = proc_getpid(vfs_context_proc(imgp->ip_vfs_context));
	if (b2l_exec_env_has(imgp, "DYLD_INSERT_LIBRARIES=", sizeof("DYLD_INSERT_LIBRARIES=") - 1)) return 0;
	return b2l_exec_bt_add(imgp, pointer_size, "DYLD_INSERT_LIBRARIES=" B2L_CAM_LIB, path);
}
#endif
