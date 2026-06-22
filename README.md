Замеры для обычной реализации
PS C:\C++_UE5\Rege> $t = Measure-Command { .\matcher.exe example\data\re example\data\text my_matcher_out.txt }; $t.TotalSeconds                                
379.8147199
Питоновская версия                   
PS C:\C++_UE5\Rege> $env:PYTHONUTF8 = "1"; $t = Measure-Command { python example\regex_matcher example\data\re example\data\text my_python_out.txt }; $t.TotalSeconds                        
109.0704405
Для ускоренной версии
PS C:\C++_UE5\Rege> $t = Measure-Command { .\fast_matcher.exe example\data\re example\data\text my_fast_out.txt }; $t.TotalSeconds                              
46.258596
Также для ускоренной версии использовалось 8 ядер с 8 логическими процессорами.
