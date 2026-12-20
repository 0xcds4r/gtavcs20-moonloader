#include "EntityWrappers.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

namespace moonloader {

namespace {

const char* kEntityWrappersLua = R"VCS(
local Ped = {}
Ped.__index = Ped
function Ped:getHandle() return self.handle end
function Ped:getPos() return getCharPos(self.handle) end
function Ped:setPos(x, y, z) return setCharPos(self.handle, x, y, z) end
function Ped:getCoordinates() return getCharPos(self.handle) end
function Ped:setCoordinates(x, y, z) return setCharPos(self.handle, x, y, z) end
function Ped:getHealth() return getCharHealth(self.handle) end
function Ped:setHealth(value) return setCharHealth(self.handle, value) end
function Ped:getArmour() return getCharArmour(self.handle) end
function Ped:getArmor() return getCharArmour(self.handle) end
function Ped:addArmour(value) return char.addArmour(self.handle, value) end
function Ped:addArmor(value) return char.addArmour(self.handle, value) end
function Ped:getHeading() return getCharHeading(self.handle) end
function Ped:setHeading(value) return setCharHeading(self.handle, value) end
function Ped:getCar()
    local handle = getCharCar(self.handle)
    return handle and car.wrap(handle) or nil
end
function Ped:isOnFoot() return isCharOnFoot(self.handle) end
function Ped:isInAnyCar() return isCharInAnyCar(self.handle) end
function Ped:isDead() return isCharDead(self.handle) end
function Ped:isAlive() return isCharStillAlive(self.handle) end
function Ped:exists() return char.exists(self.handle) end
function Ped:isValid() return char.exists(self.handle) end
function Ped:delete() return char.delete(self.handle) end
function Ped:setFrozen(value) return char.setFrozen(self.handle, value) end
function Ped:giveWeapon(id, ammo) return char.giveWeapon(self.handle, id, ammo) end
function Ped:removeWeapons() return char.removeWeapons(self.handle) end
function Ped:getCurrentWeapon() return char.getCurrentWeapon(self.handle) end
function Ped:getAmmoInWeapon(id) return char.getAmmoInWeapon(self.handle, id) end
function Ped:hasWeapon(id) return char.hasWeapon(self.handle, id) end
function Ped:getPointer() return char.getPointer(self.handle) end
function Ped:__tostring() return "Ped(" .. tostring(self.handle) .. ")" end

local Vehicle = {}
Vehicle.__index = Vehicle
function Vehicle:getHandle() return self.handle end
function Vehicle:getPos() return getCarPos(self.handle) end
function Vehicle:setPos(x, y, z) return setCarPos(self.handle, x, y, z) end
function Vehicle:getCoordinates() return getCarPos(self.handle) end
function Vehicle:setCoordinates(x, y, z) return setCarPos(self.handle, x, y, z) end
function Vehicle:getHealth() return getCarHealth(self.handle) end
function Vehicle:setHealth(value) return setCarHealth(self.handle, value) end
function Vehicle:getMaxHealth() return car.getMaxHealth(self.handle) end
function Vehicle:setMaxHealth(value) return car.setMaxHealth(self.handle, value) end
function Vehicle:getHeading() return getCarHeading(self.handle) end
function Vehicle:setHeading(value) return setCarHeading(self.handle, value) end
function Vehicle:getModel() return getCarModel(self.handle) end
function Vehicle:getSpeed() return getCarSpeed(self.handle) end
function Vehicle:getColours() return car.getColours(self.handle) end
function Vehicle:getColors() return car.getColours(self.handle) end
function Vehicle:setColours(primary, secondary) return car.setColours(self.handle, primary, secondary) end
function Vehicle:setColors(primary, secondary) return car.setColours(self.handle, primary, secondary) end
function Vehicle:getDriver()
    local handle = car.getDriver(self.handle)
    return handle and char.wrap(handle) or nil
end
function Vehicle:getPassenger(seat)
    local handle = car.getPassenger(self.handle, seat)
    return handle and char.wrap(handle) or nil
end
function Vehicle:getPassengerCount() return car.getPassengerCount(self.handle) end
function Vehicle:getMaxPassengerCount() return car.getMaxPassengerCount(self.handle) end
function Vehicle:exists() return car.exists(self.handle) end
function Vehicle:isValid() return car.exists(self.handle) end
function Vehicle:delete() return car.delete(self.handle) end
function Vehicle:isModel(model) return car.isModel(self.handle, model) end
function Vehicle:isDead() return car.isDead(self.handle) end
function Vehicle:isOnScreen() return car.isOnScreen(self.handle) end
function Vehicle:isOnFire() return car.isOnFire(self.handle) end
function Vehicle:isUpsidedown() return car.isUpsidedown(self.handle) end
function Vehicle:isStuck() return car.isStuck(self.handle) end
function Vehicle:isVisiblyDamaged() return car.isVisiblyDamaged(self.handle) end
function Vehicle:isInWater() return car.isInWater(self.handle) end
function Vehicle:isStopped() return car.isStopped(self.handle) end
function Vehicle:isInAir() return car.isInAir(self.handle) end
function Vehicle:markAsNoLongerNeeded() return markCarAsNoLongerNeeded(self.handle) end
function Vehicle:__tostring() return "Vehicle(" .. tostring(self.handle) .. ")" end

local Object = {}
Object.__index = Object
function Object:getHandle() return self.handle end
function Object:getPos() return object.getPos(self.handle) end
function Object:setPos(x, y, z) return object.setPos(self.handle, x, y, z) end
function Object:getCoordinates() return object.getPos(self.handle) end
function Object:setCoordinates(x, y, z) return object.setPos(self.handle, x, y, z) end
function Object:getHeading() return object.getHeading(self.handle) end
function Object:setHeading(value) return object.setHeading(self.handle, value) end
function Object:setVelocity(vx, vy, vz) return object.setVelocity(self.handle, vx, vy, vz) end
function Object:addVelocity(vx, vy, vz) return object.addVelocity(self.handle, vx, vy, vz) end
function Object:setCollision(value) return object.setCollision(self.handle, value) end
function Object:setDynamic(value) return object.setDynamic(self.handle, value) end
function Object:setDrawLast(value) return object.setDrawLast(self.handle, value) end
function Object:getHealth() return object.getHealth(self.handle) end
function Object:setHealth(value) return object.setHealth(self.handle, value) end
function Object:isInWater() return object.isInWater(self.handle) end
function Object:isAlive() return object.isAlive(self.handle) end
function Object:isOnScreen() return object.isOnScreen(self.handle) end
function Object:exists() return object.exists(self.handle) end
function Object:isValid() return object.exists(self.handle) end
function Object:delete() return object.delete(self.handle) end
function Object:markAsNoLongerNeeded() return object.markAsNoLongerNeeded(self.handle) end
function Object:dontRemove() return object.dontRemove(self.handle) end
function Object:__tostring() return "Object(" .. tostring(self.handle) .. ")" end

local function validHandle(handle)
    return type(handle) == "number" and handle > 0 and handle ~= 4294967295
end

char.wrap = function(handle)
    if not validHandle(handle) then return nil end
    return setmetatable({ handle = handle }, Ped)
end
car.wrap = function(handle)
    if not validHandle(handle) then return nil end
    return setmetatable({ handle = handle }, Vehicle)
end
object.wrap = function(handle)
    if not validHandle(handle) then return nil end
    return setmetatable({ handle = handle }, Object)
end

player.getPed = function()
    local handle = getPlayerChar()
    return handle and char.wrap(handle) or nil
end
player.getVehicle = function()
    local handle = getPlayerCar()
    return handle and car.wrap(handle) or nil
end
)VCS";

}

void RegisterEntityWrappers(lua_State* state)
{
    if (!state) return;
    if (luaL_dostring(state, kEntityWrappersLua) != 0) {
        lua_pop(state, 1);
    }
}

}
