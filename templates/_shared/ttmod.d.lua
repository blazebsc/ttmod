---@meta ttmod
-- TTMod script API annotations for editors (LuaLS / Luau-LSP).
-- Shipped inside every `ttmod new` scaffold (templates/_shared).
-- Reference: docs/runtime/lua.md. Failures raise structured errors
-- naming the binding and the fix (e.g. missing permission).

---@class TTModLog
---@field info fun(msg: string)
---@field warn fun(msg: string)
---@field error fun(msg: string)

---@class TTModVersion
---@field string fun(): string

---@class TTModConfig
---@field get fun(key: string): any
---@field get_all fun(): table<string, any>
---@field set fun(key: string, value: any): boolean

---@class TTModModRow
---@field id string
---@field version string
---@field enabled boolean
---@field has_plugin boolean
---@field packaged boolean
---@field recommend string
---@field license string
---@field authors string
---@field homepage string
---@field update_url string
---@field apis table<string, string>

---@class TTModMods
---@field list fun(): TTModModRow[]
---@field get fun(id: string): TTModModRow|nil

---@class TTModGameState
---@field episodes integer[]
---@field archives integer
---@field resdesc integer
---@field saves integer
---@field others integer
---@field save_dir string
---@field screen string
---@field last_scene string
---@field episode string
---@field choice string
---@field save_slot string

---@class TTModGame
---@field state fun(): TTModGameState
---@field on_script fun(script: string, source: string): boolean
---@field get fun(key: string): string|nil
---@field set fun(key: string, value: string|number|boolean|nil): boolean

---@class TTModEvents
---@field on fun(event: string, fn: fun(value: string)): integer
---@field off fun(token: integer): boolean
---@field emit fun(event: string, value?: string): boolean

---@class TTModScheduler
---@field after fun(seconds: number, fn: fun()): integer
---@field every fun(seconds: number, fn: fun()): integer
---@field cancel fun(token: integer): boolean

---@class TTModInput
---@field bind fun(key: string, fn: fun()): integer
---@field unbind fun(token: integer): boolean
---@field is_down fun(key: string): boolean

---@class TTModApis
---@field get fun(id: string): table<string, string>|nil
---@field list fun(): table<string, table<string, string>>

---@class TTModUi
---@field queue fun(source: string): boolean
---@field menu_button fun(label: string, fn: fun()): integer
---@field remove_button fun(token: integer): boolean

---@class TTModFs
---@field read fun(rel: string): string
---@field write fun(rel: string, data: string): boolean

---@class TTModNative
---@field [string] table<string, fun(...): any>

---@class TTMod
---@field log TTModLog
---@field version TTModVersion
---@field config TTModConfig
---@field mods TTModMods
---@field game TTModGame
---@field events TTModEvents
---@field scheduler TTModScheduler
---@field input TTModInput
---@field apis TTModApis
---@field ui TTModUi
---@field fs TTModFs
---@field native TTModNative

---@type TTMod
ttmod = ttmod or {}
