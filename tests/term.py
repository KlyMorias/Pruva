from interact import Desk

def test():
    with Desk('terminal') as vm:
        vm.ready();vm.key('ret',.55)
        vm.key('meta_l-t',.55)
        vm.wait('Window open: Terminal')
        vm.clean_shot('system')
        vm.text('mkdir Ada\ncd Ada\nyaz test.txt Deniz\nls\ncat test.txt\n',.12)
        vm.wait('Terminal: folder created',4)
        vm.wait('Terminal: note created',4)
        vm.clean_shot('dosyalar')
        vm.text('aç test.txt\n')
        vm.wait('Window open: Notlar arg=10',7)
        vm.clean_shot('transfer')
        vm.key('alt-f4',.4); vm.key('alt-f4',.4)
        vm.key('f1',.55)
        vm.wait('Window open: Kılavuz')
        vm.clean_shot('guide')
        for ch in ['2','3','4','5','6','7','8','9']:
            vm.key(ch,.4);vm.shot('guide'+ch)
        vm.key('1',.4);vm.key('end',.4);vm.shot('scroll')
        print(vm.read()[-480:])
if __name__=='__main__':test()
