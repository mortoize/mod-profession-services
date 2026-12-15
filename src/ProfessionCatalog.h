/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PROFESSION_SERVICES_CATALOG_H
#define PROFESSION_SERVICES_CATALOG_H
#include "ProfessionPolicy.h"

namespace ProfessionServices
{
bool LoadCatalog(std::map<uint16_t, Profession>& catalog, std::string& revision, std::string& error);
std::string Hash(std::string const& material);
} // namespace ProfessionServices
#endif
