-- A shared module: runs once, survives scene changes.
local module = { runs = 0 }
module.runs = module.runs + 1
return module
