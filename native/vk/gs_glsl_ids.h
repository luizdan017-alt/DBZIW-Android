/* gs_glsl_ids.h - GERADO por tools/gen_glsl_ids.py. Nao editar. */
#ifndef GS_GLSL_IDS_H
#define GS_GLSL_IDS_H
#include <stdint.h>
enum { VKGL_VS_GENERAL, VKGL_VS_NAT, VKGL_VS_BLIT, VKGL_FS_VAR, VKGL_FS_UBER, VKGL_FS_BLIT, VKGL_FS_COPY, VKGL_FS_GRADE, VKGL_FS_GRADE_LIN, VKGL_FS_DEFL, VKGL_FS_DEFL_GRADE, VKGL_KIND_COUNT };
static const struct { uint64_t hash; int kind; } vkgl_glsl_ids[] = {
    {0x85fb5d6826e8ac42ull, VKGL_VS_GENERAL},   /* k_vs */
    {0x8766b056e23ba917ull, VKGL_VS_NAT},   /* k_vs_nat */
    {0x2b8f6552b46de7a9ull, VKGL_VS_BLIT},   /* k_blit_vs */
    {0xdf8dab4f37d58ca0ull, VKGL_FS_VAR},   /* k_fs_var */
    {0xd9b1624e191281fdull, VKGL_FS_UBER},   /* k_fs */
    {0x6e1254a8ec75f412ull, VKGL_FS_BLIT},   /* k_blit_fs */
    {0xb59db8e7a07e8e7dull, VKGL_FS_COPY},   /* k_copy_fs */
    {0x7b2ba6fceb0334c6ull, VKGL_FS_GRADE},   /* k_grade_fs */
    {0x22dd431907376418ull, VKGL_FS_GRADE_LIN},   /* k_grade_lin_fs */
    {0xb20ead3c345626a2ull, VKGL_FS_DEFL},   /* k_defl_fs */
    {0x7209f9505c20ef64ull, VKGL_FS_DEFL_GRADE},   /* k_defl_grade_fs */
};
#endif
