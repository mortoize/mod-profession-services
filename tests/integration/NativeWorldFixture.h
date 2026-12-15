/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PROFESSION_SERVICES_NATIVE_WORLD_FIXTURE_H
#define PROFESSION_SERVICES_NATIVE_WORLD_FIXTURE_H
#include "World.h"
#include "WorldMock.h"
#include <memory>

class ProfessionNativeWorldFixture
{
  public:
    ProfessionNativeWorldFixture() : _previous(std::move(sWorld))
    {
        auto mock = std::make_unique<testing::NiceMock<WorldMock>>();
        ON_CALL(*mock, getIntConfig(CONFIG_MAX_PRIMARY_TRADE_SKILL)).WillByDefault(testing::Return(2));
        sWorld = std::move(mock);
    }
    ~ProfessionNativeWorldFixture() { sWorld = std::move(_previous); }
    ProfessionNativeWorldFixture(ProfessionNativeWorldFixture const&) = delete;
    ProfessionNativeWorldFixture& operator=(ProfessionNativeWorldFixture const&) = delete;

  private:
    std::unique_ptr<IWorld> _previous;
};
#endif
