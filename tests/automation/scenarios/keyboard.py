FIXTURE = 'form/index.html'
def run(b, origin):
    b.call('fill', b.find('textbox', 'Name'), 'AutoStar')
    b.call('press', 'Tab')
    b.call('press', 'Enter')
    b.expect_text('#result', 'Submitted: AutoStar')
