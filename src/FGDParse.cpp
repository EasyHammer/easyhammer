#include "EasyHammer/FGDParse.h"

#include <toolpp/FGD.h>

#include <cstdio>
#include <filesystem>

FGDDocument ParseFGD(const std::filesystem::path& path) {
    FGDDocument doc;

    try {
        toolpp::FGD fgd(path);

        for (const auto& [classTypeView, entView] : fgd.getEntities()) {
            FGDEntity ent;
            ent.classType = std::string(classTypeView);
            ent.description = std::string(entView.description);

            for (const auto& cp : entView.classProperties) {
                ent.classProperties.emplace_back(std::string(cp.name), std::string(cp.arguments));
            }

            for (const auto& f : entView.fields) {
                FGDField field;
                field.name = std::string(f.name);
                field.valueType = std::string(f.valueType);
                field.displayName = std::string(f.displayName);
                field.defaultValue = std::string(f.valueDefault);
                field.description = std::string(f.description);
                field.readonly = f.readonly;
                field.reportable = f.reportable;
                ent.fields.push_back(std::move(field));
            }

            for (const auto& fc : entView.fieldsWithChoices) {
                // Choices are exposed as a flag-style group in our UI
                FGDFlagGroup fg;
                fg.name = std::string(fc.name);
                fg.displayName = std::string(fc.displayName);
                for (const auto& c : fc.choices) {
                    FGDFflag fl;
                    fl.value = 0;
                    fl.displayName = std::string(c.displayName);
                    fl.enabledByDefault = false;
                    fl.description = std::string(c.value);
                    fg.flags.push_back(std::move(fl));
                }
                ent.flagGroups.push_back(std::move(fg));
            }

            for (const auto& ff : entView.fieldsWithFlags) {
                FGDFlagGroup fg;
                fg.name = std::string(ff.name);
                fg.displayName = std::string(ff.displayName);
                for (const auto& fl : ff.flags) {
                    FGDFflag flag;
                    flag.value = fl.value;
                    flag.displayName = std::string(fl.displayName);
                    flag.enabledByDefault = fl.enabledByDefault;
                    flag.description = std::string(fl.description);
                    fg.flags.push_back(std::move(flag));
                }
                ent.flagGroups.push_back(std::move(fg));
            }

            for (const auto& io : entView.inputs) {
                FGDIO in;
                in.name = std::string(io.name);
                in.valueType = std::string(io.valueType);
                in.description = std::string(io.description);
                ent.inputs.push_back(std::move(in));
            }

            for (const auto& io : entView.outputs) {
                FGDIO out;
                out.name = std::string(io.name);
                out.valueType = std::string(io.valueType);
                out.description = std::string(io.description);
                ent.outputs.push_back(std::move(out));
            }

            doc.entities.push_back(std::move(ent));
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "FGD parse error (%s): %s\n", path.string().c_str(), e.what());
    }

    return doc;
}

const FGDEntity* FindEntity(const FGDDocument& doc, const std::string& classType) {
    for (const auto& ent : doc.entities) {
        if (ent.classType == classType) return &ent;
    }
    return nullptr;
}
