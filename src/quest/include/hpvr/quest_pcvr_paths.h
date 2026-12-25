#pragma once

// PCVR (Windows OpenXR + Vulkan) host policy shared by pcvr/src/pcvr_main.cpp
// and the _WIN32 branch of QuestScene::LoadFromOwnedData. Pure path / string
// logic only, so the host test suite checks it without a runtime or headset.

#include <filesystem>
#include <string_view>
#include <vector>

namespace hpvr::quest {

// Saves live in the host's per-user private folder (…\HPVR\PCVR\files\SaveGames)
// and must never lie inside the imported game data.
inline bool IsPcvrPrivateSaveRoot(const std::filesystem::path& data_root,const std::filesystem::path& save_root){
    const auto save=save_root.lexically_normal();
    const auto data=data_root.lexically_normal();
    if(save.filename()!="SaveGames"||!save.is_absolute()||data.empty())return false;
    auto d=data.begin();
    auto s=save.begin();
    for(;d!=data.end()&&s!=save.end();++d,++s){
        if(d->empty())continue;  // trailing separator of "C:\HP\"
        // Windows paths are case-insensitive; compare ASCII-folded elements.
        const auto a=d->native();
        const auto b=s->native();
        if(a.size()!=b.size())break;
        bool same=true;
        for(std::size_t i=0;i<a.size()&&same;++i){
            auto x=a[i],y=b[i];
            if(x>='A'&&x<='Z')x=static_cast<decltype(x)>(x-'A'+'a');
            if(y>='A'&&y<='Z')y=static_cast<decltype(y)>(y-'A'+'a');
            same=x==y;
        }
        if(!same)break;
    }
    // Every data element matched: the save folder is the data folder or inside it.
    while(d!=data.end()&&d->empty())++d;
    return d!=data.end();
}

// HPVR_XR_RUNTIME = auto | system | steamvr | meta | vdxr (empty = system).
enum class PcvrRuntimePolicy { System, Auto, SteamVr, Meta, Vdxr, Invalid };

inline PcvrRuntimePolicy ParsePcvrRuntimePolicy(std::wstring_view value){
    if(value.empty()||value==L"system")return PcvrRuntimePolicy::System;
    if(value==L"auto")return PcvrRuntimePolicy::Auto;
    if(value==L"steamvr")return PcvrRuntimePolicy::SteamVr;
    if(value==L"meta")return PcvrRuntimePolicy::Meta;
    if(value==L"vdxr")return PcvrRuntimePolicy::Vdxr;
    return PcvrRuntimePolicy::Invalid;
}

inline const char* PcvrRuntimePolicyName(PcvrRuntimePolicy policy){
    switch(policy){
    case PcvrRuntimePolicy::System:return "system";
    case PcvrRuntimePolicy::Auto:return "auto";
    case PcvrRuntimePolicy::SteamVr:return "steamvr";
    case PcvrRuntimePolicy::Meta:return "meta";
    case PcvrRuntimePolicy::Vdxr:return "vdxr";
    case PcvrRuntimePolicy::Invalid:break;
    }
    return "invalid";
}

// The running server process whose install folder holds the runtime manifest.
// auto looks for a running SteamVR.
inline const wchar_t* PcvrRuntimeProcessName(PcvrRuntimePolicy policy){
    switch(policy){
    case PcvrRuntimePolicy::Meta:return L"OVRServer_x64.exe";
    case PcvrRuntimePolicy::Vdxr:return L"VirtualDesktop.Streamer.exe";
    case PcvrRuntimePolicy::Auto:
    case PcvrRuntimePolicy::SteamVr:return L"vrserver.exe";
    default:return nullptr;
    }
}

// Manifest beside the running server executable (image_directory = its folder).
inline std::filesystem::path PcvrRuntimeManifestFromProcess(PcvrRuntimePolicy policy,const std::filesystem::path& image_directory){
    switch(policy){
    case PcvrRuntimePolicy::Meta:return image_directory/"oculus_openxr_64.json";
    case PcvrRuntimePolicy::Vdxr:return image_directory/"OpenXR"/"virtualdesktop-openxr.json";
    // …\SteamVR\bin\win64\vrserver.exe -> …\SteamVR\steamxr_win64.json
    case PcvrRuntimePolicy::Auto:
    case PcvrRuntimePolicy::SteamVr:return image_directory.parent_path().parent_path()/"steamxr_win64.json";
    default:return {};
    }
}

// Default install locations tried when Meta / Virtual Desktop is not running.
inline std::vector<std::filesystem::path> PcvrRuntimeFallbackManifests(PcvrRuntimePolicy policy,const std::filesystem::path& program_files){
    if(program_files.empty())return {};
    if(policy==PcvrRuntimePolicy::Vdxr)
        return {program_files/"Virtual Desktop Streamer"/"OpenXR"/"virtualdesktop-openxr.json"};
    if(policy==PcvrRuntimePolicy::Meta)
        return {program_files/"Meta Horizon"/"Support"/"oculus-runtime"/"oculus_openxr_64.json",
                program_files/"Oculus"/"Support"/"oculus-runtime"/"oculus_openxr_64.json"};
    return {};
}

// A policy that names a runtime fails when it is not found; auto and system
// fall back to the system default runtime.
constexpr bool PcvrRuntimePolicyRequiresManifest(PcvrRuntimePolicy policy){
    return policy==PcvrRuntimePolicy::SteamVr||policy==PcvrRuntimePolicy::Meta||policy==PcvrRuntimePolicy::Vdxr;
}

}  // namespace hpvr::quest
