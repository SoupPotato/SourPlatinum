nitrosdk_subproject = subproject('NitroSDK')
nitrosdk_arm7_dep = nitrosdk_subproject.get_variable('nitrosdk_arm7_dep')

arm7_srcs = files(
    'src/main.c',
    'twlwifi/card.c',
    'twlwifi/crypto.c',
    'twlwifi/driver.c',
    'twlwifi/init.c',
    'twlwifi/tail.c',
    'twlwifi/wmi.c',
)

arm7_lcf = custom_target('ichneumon_sub.lcf',
    output: 'ichneumon_sub.lcf',
    input: [files('ichneumon_sub.lsf'), files('ichneumon_sub.lcf.template')],
    command: [makelcf_exe, '@INPUT@', '@OUTPUT@']
)

arm7_fp_lib = meson.project_source_root() / 'subprojects' / 'NitroSDK-4.2.30001' / 'components' / 'ichneumon' / 'FP_fullI_v4t_LE.a'

arm7_link_args = [
    fs.relative_to(arm7_fp_lib, meson.global_build_root()),
    '-w', 'off',
    '-proc', 'arm7tdmi',
    '-nopic',
    '-nopid',
    '-interworking',
    '-map', 'closure,unused',
    '-symtab', 'sort',
    '-msgstyle', 'gcc',
    '-m', '_start',
    '-sym', 'on',
    fs.relative_to(arm7_lcf.full_path(), meson.global_build_root()),
]

ichneumon_sub = executable('ichneumon_sub',
    sources: arm7_srcs,
    c_args: ['-wrap:sdk', '2.0/sp1p2', '-DSP1P3_BUG_FOR_CONDITIONAL_ASM_INSTRUCTIONS'],
    dependencies: [nitrosdk_arm7_dep],
    link_args: arm7_link_args,
    link_depends: arm7_lcf,
    native: false
)
