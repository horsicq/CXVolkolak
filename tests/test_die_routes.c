#include <xxdebugscript/xxdebugscript_die.h>

#include <stdio.h>
#include <string.h>

int main(void)
{
    static const struct {
        const char *detection;
        xxdebugscript_die_variant variant;
        const char *path;
    } cases[] = {
        {"PE: UPX(4.22)[NRV]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_UPX_win.ds"},
        {"PE32: Packer: (Win)Upack (0.39)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_WinUpack_win.ds"},
        {"PE: Protector: Fish PE (1.4)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_Fish_PE_Packer_win.ds"},
        {"PE: Protector: FishPE Shield (1.12/1.16)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE: Packer: ASmdead", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_ASmdead_win.ds"},
        {"PE: Packer: Chameleos", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_Chameleos_win.ds"},
        {"PE: Packer: Eronana", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_Eronana_win.ds"},
        {"PE: Packer: Fatpack", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_Fatpack_win.ds"},
        {"PE: Packer: Packed-Infected-PE", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_Packed_Infected_PE_win.ds"},
        {"PE: Packer: PE File Packer", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_PE_File_Packer_win.ds"},
        {"PE: Packer: PE Packer by levanvn", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_PE_Packer_levanvn_win.ds"},
        {"PE: Packer: PE Runtime Packer", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_PE_Runtime_Packer_win.ds"},
        {"PE: Packer: pinkie-pie", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_pinkie_pie_win.ds"},
        {"PE: Packer: QingQiz", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_QingQiz_win.ds"},
        {"PE: Packer: AlushPacker", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_AlushPacker_win.ds"},
        {"PE: Packer: TinyLoad", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_TinyLoad_win.ds"},
        {"PE: Packer: troglodyte9", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_troglodyte9_win.ds"},
        {"PE: Packer: Uchiha", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_Uchiha_win.ds"},
        {"PE: Packer: xor_packer", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_xor_packer_win.ds"},
        {"PE32: Cryptor: RCryptor (1.5 Private)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_RCryptor_win.ds"},
        {"PE32: Cryptor: RCryptor (2.0)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_RCryptor_win.ds"},
        {"PE32: Cryptor: RPCrypt (2.0) [modified]", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Cryptor: AverCryptor (1.02) [TEA section loader]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/cryptor_AverCryptor_win.ds"},
        {"PE32: Cryptor: AverCryptor (1.02) [modified]", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: Pohernah (1.0.3) [TEA section loader]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_Pohernah_win.ds"},
        {"PE32: Protector: Morphnah (1.0.2)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: Confuser (1.9.0.0) [Compressor]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Confuser_unpack_dotnet.ds"},
        {"PE32: Protector: Confuser (1.9.0.0)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: ConfuserEx (1.6.0) [Compressor]", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: ConfuserEx (1.6.0) [Compressor loader]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_ConfuserEx_unpack_dotnet.ds"},
        {"PE32: Protector: ConfuserEx (1.6.0) [Normal string constants]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/obfuscator_ConfuserEx_dotnet.ds"},
        {"MSDOS: Packer: DIET (1.45f) [COM payload]", XXDEBUGSCRIPT_DIE_DEFAULT, "COM/packer_Diet.ds"},
        {"MSDOS: Packer: DIET (1.45f)", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/packer_DIET.ds"},
        {"MSDOS: Packer: ExeLITE (1.00)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"MSDOS: Packer: ExeLITE (2.00S)", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/packer_ELITE.ds"},
        {"MSDOS: Packer: PRO-PACK (2.08)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"MSDOS: Packer: PRO-PACK (2.13-2.14)", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/packer_PRO-PACK.ds"},
        {"MSDOS: Protector: Cruncher (1.0) [COM payload]", XXDEBUGSCRIPT_DIE_DEFAULT, "COM/packer_CRUNCH.ds"},
        {"MSDOS: Protector: Cruncher (1.0) [MZ payload]", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/packer_CRUNCH.ds"},
        {"PE32: Packer: MPRESS [.NET]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_MPRESS_dotnet.ds"},
        {"PE32: Packer: MPRESS", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_MPRESS_win.ds"},
        {"PE32: Protector: LoGiC.NET (1.5) [Full protection, MD5 overlay]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_LoGiC.NET_dotnet.ds"},
        {"PE32: Protector: LoGiC.NET [String encryption: additive UTF16]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_LoGiC.NET_dotnet.ds"},
        {"ELF: UPX [NRV]", XXDEBUGSCRIPT_DIE_FREEBSD, "ELF/packer_UPX_freebsd.ds"},
        {"ELF64: UPX", XXDEBUGSCRIPT_DIE_ELF_SHARED, "ELF/packer_UPX_linux_so.ds"},
        {"COM: Packer: UPX", XXDEBUGSCRIPT_DIE_DEFAULT, "COM/packer_UPX_com.ds"},
        {"Mach-O64: Packer: UPX (5.31) [NRV]", XXDEBUGSCRIPT_DIE_DEFAULT, "MACH/packer_UPX_macos.ds"},
        {"Mach-O32: UPX", XXDEBUGSCRIPT_DIE_DEFAULT, "MACH/packer_UPX_macos.ds"},
        {"MSDOS: SFX: Squeeze It", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/sfx_Squeeze.ds"},
        {"MSDOS: SFX: CHZ SFX (ChSFX) (1.1)", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/sfx_ChSFX.ds"},
        {"MSDOS: SFX: PKZIP-SFX (1.1(1989-90))", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/sfx_PKZIP-SFX.ds"},
        {"MSDOS: SFX: PKSFX [ARC]", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/sfx_PKARC.ds"},
        {"MSDOS: SFX: PKSFX", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"MSDOS: SFX: ARC SFX [1988-89 by NoGate Consulting]", XXDEBUGSCRIPT_DIE_DEFAULT, "MSDOS/sfx_NoGate_PAK.ds"},
        {"MSDOS: SFX: ARC SFX (7.1) [1990 by System Enhancement Associates (SEA), Inc.]", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE: Installer: Inno Setup Module (6.2) [with stub]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/installer_Inno_Setup.ds"},
        {"PE: Installer: Inno Setup Module (6.2) [uninstall, unicode]", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE: Installer: Nullsoft Scriptable Install System (3.10)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/installer_Nullsoft_Scriptable_Install_System.ds"},
        {"PE: SFX: 7-Zip", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/sfx_7z.ds"},
        {"PE: Installer: InstallShield (12.0)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/installer_InstallShield_12.ds"},
        {"PE: Installer: InstallShield (2.02.001)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE: Installer: Eschalon Installer (3.1)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/sfx_Eschalon_EPSF.ds"},
        {"NE: Installer: InstallShield (3.x) [16-bit SFX, descriptor 4]", XXDEBUGSCRIPT_DIE_DEFAULT, "NE/installer_InstallShield_3_SFX.ds"},
        {"NE: Installer: ARC v2 [F-MACROW]", XXDEBUGSCRIPT_DIE_DEFAULT, "NE/installer_ARC_v2.ds"},
        {"NE: Installer: ARC v2", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"NE: Installer: Knowledge Dynamics RED (1.00) [WWF In Your House]", XXDEBUGSCRIPT_DIE_DEFAULT, "NE/installer_RED_WWF_In_Your_House.ds"},
        {"NE: Installer: Knowledge Dynamics RED", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE: Installer: PackageForTheWeb (2.02.001) [NHL 99 Roster Update II]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/installer_PackageForTheWeb_NHL99.ds"},
        {"PE: Installer: PackageForTheWeb (2.02.001) [InstallShield]", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE: SFX: PowerArchiver SFX Maker", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/sfx_PowerArchiver_SFX_Maker.ds"},
        {"PE: SFX: PowerArchiver Workshop", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/sfx_PowerArchiver_Workshop.ds"},
        /* Changed and newly added PE signatures covered by debug scripts. */
        {"PE32: Packer: MPRESS (2.01-2.19)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_MPRESS_win.ds"},
        {"PE32: Packer: JExeCompressor(1.0)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_JExeCompressor_win.ds"},
        {"PE32: Cryptor: ExeSax(0.9.1)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_ExeSax_win.ds"},
        {"PE32: Protector: HidePE(0.1 by BGCorp)[VBOX 4.3 MTE]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_HidePE_win.ds"},
        {"PE32: Protector: HidePE (0.1 by BGCorp) [ASProtect 1.2 New Strain]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_HidePE_win.ds"},
        {"PE32: Protector: HidePE by BGCorp(0.1)[VBOX 4.3 MTE]", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: PESpin(1.33)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_PESpin_win.ds"},
        {"PE32: Protector: Break-Into-Pattern(0.1)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/packer_BIP_win.ds"},
        {"PE32: Cryptor: Anslym Crypter", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_AnslymPacker_win.ds"},
        {"PE32: Protector: AnslymPacker[TEST]", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_AnslymPacker_win.ds"},
        {"PE32: Protector: EazFuscator", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Eazfuscator_dotnet.ds"},
        {"PE64: Protector: Oreans CodeVirtualizer", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Oreans_CodeVirtualizer_win.ds"},
        {"PE64: Obfuscator: OLLVM", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/obfuscator_OLLVM_win.ds"},
        {"PE64: Obfuscator: xVMP", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/obfuscator_xVMP_win.ds"},
        {"PE64: Obfuscator: binprotect", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/obfuscator_binprotect_win.ds"},
        {"PE64: Protector: Alcatraz", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Alcatraz_win.ds"},
        {"PE64: Obfuscator: PERSES", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/obfuscator_PERSES_win.ds"},
        {"PE64: Obfuscator: es3n1n/obfuscator", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/obfuscator_es3n1n_win.ds"},
        {"PE32: Protector: NTkrnl Protector (0.1)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_NTkrnl_win.ds"},
        {"PE32: Protector: NTkrnl Protector (0.15)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_NTkrnl_win.ds"},
        {"PE32: Protector: Obsidium", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Obsidium_win.ds"},
        {"PE32: Protector: Armadillo", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Armadillo_win.ds"},
        {"PE32: Protector: Armadillo (6.X-9.X)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: Armadillo (3.X-9.X)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: Enigma", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Enigma_win.ds"},
        {"PE32: Protector: Enigma(5.70)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: Enigma (1.52 build 2008.11.28 1:47:15)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Enigma155_win.ds"},
        {"PE32: Protector: Enigma (1.52 build 2009.7.25 14:2:48)", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Enigma168_win.ds"},
        {"PE32: Protector: Enigma (1.52 build 2010.1.1 0:0:0)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE64: Protector: Enigma", XXDEBUGSCRIPT_DIE_DEFAULT, "PE/protector_Enigma820_win.ds"},
        /* New detections without a debug script stay unrouted. */
        {"PE32: Protector: Venium(1.0)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Packer: StosanPack(1.0.0)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Protector: Bat2Exe", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE32: Obfuscator: CobraObfuscator", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE: Compiler: UPX", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE: ../UPX", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"ZIP: UPX", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"Mach-O64: Protector: Virbox", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"PE:   ", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"Amiga: Packer: PowerPacker (1.1b)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
        {"Amiga: Packer: CrunchMania (1.0)", XXDEBUGSCRIPT_DIE_DEFAULT, NULL},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        const xxdebugscript_die_route *route = xxdebugscript_die_lookup_text(cases[i].detection, cases[i].variant);
        const char *actual = route ? route->script : NULL;
        if ((actual == NULL) != (cases[i].path == NULL) ||
            (actual && strcmp(actual, cases[i].path) != 0)) {
            fprintf(stderr, "Unexpected route for %s: %s\n", cases[i].detection, actual ? actual : "(none)");
            return 1;
        }
    }
    /* Specific routes win over overlapping generic detections (UPX, ASProtect). */
    static const struct {
        const char *detection;
        int priority;
    } priorities[] = {
        {"PE32: Packer: JExeCompressor(1.0)", 1},
        {"PE32: Protector: HidePE(0.1 by BGCorp)[VBOX 4.3 MTE]", 1},
        {"PE32: Packer: ASPack(2.12-2.42)", 1},
        {"PE32: Packer: FSG(1.0)", 1},
        {"PE32: Packer: RLPack(1.16)[UPX 0.8x-1.2]", 2},
        {"PE32: Packer: UPX(2.90)[NRV, brute]", 0},
        {"PE32: Protector: ASProtect(1.23-2.56)", 0},
        {"PE32: Protector: NTkrnl Protector (0.1)", 1},
        {"PE32: Protector: Obsidium", 1},
        {"PE32: Protector: Armadillo", 1},
        {"PE32: Protector: Enigma", 1},
        {"PE64: Protector: Enigma", 1},
    };
    for (size_t i = 0; i < sizeof(priorities) / sizeof(*priorities); ++i) {
        const xxdebugscript_die_route *route = xxdebugscript_die_lookup_text(priorities[i].detection, XXDEBUGSCRIPT_DIE_DEFAULT);
        if (!route || route->priority != priorities[i].priority) {
            fprintf(stderr, "Unexpected priority for %s: %d\n", priorities[i].detection, route ? route->priority : -1);
            return 1;
        }
    }
    return 0;
}
