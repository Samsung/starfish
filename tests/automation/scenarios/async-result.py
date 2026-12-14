FIXTURE = 'async-result/index.html'
def run(b, origin):
    b.call('click', b.find('button', 'Load result'))
    b.call('wait', '#loaded')
    b.expect_text('#loaded', 'Result loaded')
